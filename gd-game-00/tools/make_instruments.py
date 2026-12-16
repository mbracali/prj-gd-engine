#!/usr/bin/env python3
"""The Jam! (gd-game-00) instrument illustrations for the gamepad-mapping screens:
a 5-fret guitar, a 4-pad drum kit and a pro drum kit (pads + 3 cymbals), in the spirit
of band-game controllers but original shapes. Lane colours match the note gems.
Usage: make_instruments.py <out_dir> [preview.png]
       make_instruments.py <out_dir> shapes   -> gd00_guitar_shapes.png (body shape options)"""
import math, os, sys
import numpy as np
import cv2
import cairocffi as cairo

W, H = 1600, 900
GREEN, RED, YELLOW, BLUE, ORANGE = (0.20, 0.72, 0.34), (0.86, 0.20, 0.20), (0.95, 0.78, 0.22), (0.22, 0.48, 0.92), (0.95, 0.50, 0.16)
KICK = ORANGE
LANES = [GREEN, RED, YELLOW, BLUE, ORANGE]
INK = (0.03, 0.03, 0.04)
CHROME = [(0, (0.98, 0.98, 1.0)), (0.35, (0.70, 0.72, 0.76)), (0.5, (0.36, 0.37, 0.41)), (0.62, (0.80, 0.81, 0.85)), (1, (0.45, 0.46, 0.50))]
RNG = np.random.default_rng(5)

def lin(x0, y0, x1, y1, stops):
    g = cairo.LinearGradient(x0, y0, x1, y1)
    for o, c in stops: g.add_color_stop_rgba(o, *(c if len(c) == 4 else (*c, 1)))
    return g

def rad(cx, cy, r0, r1, stops, fx=None, fy=None):
    g = cairo.RadialGradient(fx if fx is not None else cx, fy if fy is not None else cy, r0, cx, cy, r1)
    for o, c in stops: g.add_color_stop_rgba(o, *(c if len(c) == 4 else (*c, 1)))
    return g

def shade(c, k):
    return tuple(v + (1 - v) * k if k > 0 else v * (1 + k) for v in c)

def rrect(cr, x, y, w, h, r):
    cr.new_sub_path()
    cr.arc(x + w - r, y + r, r, -math.pi / 2, 0); cr.arc(x + w - r, y + h - r, r, 0, math.pi / 2)
    cr.arc(x + r, y + h - r, r, math.pi / 2, math.pi); cr.arc(x + r, y + r, r, math.pi, 3 * math.pi / 2); cr.close_path()

def ellipse(cr, cx, cy, rx, ry):
    cr.save(); cr.translate(cx, cy); cr.scale(rx, ry); cr.new_sub_path(); cr.arc(0, 0, 1, 0, 2 * math.pi); cr.restore()

def ink(cr, w=2.5, a=1.0):
    cr.set_source_rgba(*INK, a); cr.set_line_width(w); cr.stroke()

def bevel(cr, path, w, top_a=0.35, bot_a=0.45, y0=0, y1=H):
    """inner edge light on top, dark at the bottom (clipped inside the path)"""
    cr.save(); path(); cr.clip()
    path(); cr.set_source(lin(0, y0, 0, y1, [(0, (1, 1, 1, top_a)), (0.5, (1, 1, 1, 0)), (0.5, (0, 0, 0, 0)), (1, (0, 0, 0, bot_a))]))
    cr.set_line_width(w); cr.stroke(); cr.restore()

def gloss(cr, path, x0, y0, x1, y1, a=0.22):
    """diagonal clear-coat streak clipped to the path"""
    cr.save(); path(); cr.clip()
    g = cairo.LinearGradient(x0, y0, x1, y1)
    for o, al in ((0, 0), (0.30, 0), (0.38, a), (0.46, a * 0.3), (0.52, 0), (1, 0)): g.add_color_stop_rgba(o, 1, 1, 1, al)
    cr.set_source(g); cr.paint(); cr.restore()

def screw(cr, x, y, r=4):
    cr.arc(x, y, r, 0, 2 * math.pi); cr.set_source(lin(0, y - r, 0, y + r, CHROME)); cr.fill_preserve(); ink(cr, 1, 0.8)
    cr.move_to(x - r * 0.6, y - r * 0.3); cr.line_to(x + r * 0.6, y + r * 0.3); ink(cr, 1, 0.6)

# ================================================================ guitar
NUT_X, NECK_END = 250, 1050
BODY_TAIL, BODY_S = 1570, 36  # body tail x and px per inch
def neck_y(x):  # fretboard top/bottom edge at x (slight taper)
    t = (x - NUT_X) / (NECK_END - NUT_X)
    return 433 - 7 * t, 503 + 7 * t

def fret_x(i):  # fret i position, scale-length spacing
    return NUT_X + 1250.0 * (1 - 2 ** (-i / 12))

def rpoly(cr, pts, r):  # polygon with rounded corners
    n = len(pts)
    for i in range(n):
        p0, p1, p2 = pts[i - 1], pts[i], pts[(i + 1) % n]
        d0 = math.hypot(p1[0] - p0[0], p1[1] - p0[1]) or 1; d2 = math.hypot(p2[0] - p1[0], p2[1] - p1[1]) or 1
        k0, k2 = min(r / d0, 0.5), min(r / d2, 0.5)
        a = (p1[0] + (p0[0] - p1[0]) * k0, p1[1] + (p0[1] - p1[1]) * k0)
        c = (p1[0] + (p2[0] - p1[0]) * k2, p1[1] + (p2[1] - p1[1]) * k2)
        (cr.move_to if i == 0 else cr.line_to)(*a); cr.curve_to(*p1, *p1, *c)
    cr.close_path()

def catmull(cr, P, closed=True):
    """smooth closed curve through the points (Catmull-Rom -> cubic Bezier)"""
    n = len(P)
    cr.move_to(*P[0])
    for i in range(n if closed else n - 1):
        p0, p1, p2, p3 = P[i - 1], P[i], P[(i + 1) % n], P[(i + 2) % n]
        c1 = (p1[0] + (p2[0] - p0[0]) / 6, p1[1] + (p2[1] - p0[1]) / 6)
        c2 = (p2[0] - (p3[0] - p1[0]) / 6, p2[1] - (p3[1] - p1[1]) / 6)
        cr.curve_to(*c1, *c2, *p2)
    cr.close_path()

# body outlines in inches, neck up (x>0 treble, y from the tail); drawn with the neck to the left.
# (points, smooth?, neck-join y). Original outlines in the spirit of classic electric archetypes.
GUITAR_SHAPES = {
    "single_cut": ([(-1.1, 16.35), (-2.2, 16.8), (-3.3, 16.75), (-4.35, 16.15), (-4.95, 14.95), (-4.8, 13.4), (-4.55, 12.1),
                    (-5.0, 10.6), (-5.95, 8.8), (-6.45, 6.6), (-6.35, 4.3), (-5.6, 2.3), (-4.2, 0.9), (-2.2, 0.15), (0, 0),
                    (2.2, 0.15), (4.2, 0.9), (5.6, 2.3), (6.35, 4.3), (6.45, 6.6), (6.05, 8.7), (5.3, 10.4), (4.85, 11.9),
                    (4.65, 13.4), (4.35, 14.8), (3.85, 15.9), (3.25, 16.75), (2.75, 17.0), (2.3, 16.55), (1.95, 15.4),
                    (1.55, 14.55), (1.1, 14.45)], True, 15.2),
    "double_cut": ([(-1.1, 15.0), (-2.4, 15.3), (-3.4, 16.4), (-4.2, 16.9), (-4.9, 16.4), (-5.2, 15.0), (-5.0, 13.2),
                    (-5.4, 11.4), (-6.2, 9.6), (-6.3, 7.2), (-6.0, 4.6), (-5.0, 2.3), (-3.2, 0.6), (-1.0, 0.0), (1.2, 0.1),
                    (3.4, 0.7), (5.0, 2.1), (6.0, 4.4), (6.3, 7.0), (6.0, 9.4), (5.3, 11.2), (5.0, 12.6), (5.05, 13.8),
                    (4.8, 14.9), (4.3, 15.4), (3.6, 15.2), (2.9, 14.4), (2.2, 13.6), (1.1, 13.4)], True, 14.0),
    "twin_horn":  ([(-1.1, 13.5), (-2.0, 14.2), (-3.0, 15.6), (-3.6, 16.5), (-4.3, 15.4), (-4.85, 13.0), (-4.9, 11.3),
                    (-5.8, 9.6), (-6.3, 7.0), (-6.0, 4.0), (-4.9, 1.8), (-2.9, 0.4), (0, 0), (2.9, 0.4), (4.9, 1.8),
                    (6.0, 4.0), (6.3, 7.0), (5.8, 9.6), (4.9, 11.3), (4.85, 13.0), (4.3, 15.4), (3.6, 16.5), (3.0, 15.6),
                    (2.0, 14.2), (1.1, 13.5)], True, 13.6),
    "offset":     ([(-1.1, 14.8), (-2.6, 15.6), (-4.2, 16.9), (-5.4, 16.4), (-5.6, 14.4), (-5.1, 12.4), (-5.6, 10.6),
                    (-6.6, 8.6), (-6.8, 5.6), (-6.0, 2.8), (-4.2, 0.8), (-1.6, -0.1), (1.6, 0.2), (4.2, 1.1), (5.8, 3.0),
                    (6.4, 5.6), (6.1, 7.8), (5.2, 9.4), (4.9, 11.0), (5.2, 12.6), (5.0, 13.8), (4.2, 14.2), (3.1, 13.8),
                    (2.0, 13.4), (1.1, 13.2)], True, 13.8),
    "arrow":      ([(-1.1, 15.4), (-2.1, 15.6), (-7.4, 1.6), (-6.4, 0.1), (-4.7, 0.5), (0, 5.2), (4.7, 0.5), (6.4, 0.1),
                    (7.4, 1.6), (2.1, 15.6), (1.1, 15.4)], False, 15.0),
    "angular":    ([(-1.1, 14.2), (-3.0, 14.4), (-7.6, 6.6), (-7.1, 4.6), (-4.4, 3.8), (-2.8, 0.4), (1.4, -0.2), (3.0, 2.6),
                    (5.6, 3.2), (6.6, 4.6), (3.6, 9.4), (4.3, 17.2), (3.1, 17.8), (1.1, 13.9)], False, 14.0),
}
GUITAR_SHAPE = "arrow"  # chosen 12-16
FINISH = "black"  # black | base (greyscale body only) | none (everything but the body fill)

def guitar(cr, shape=None, hardware=True):
    global NECK_END
    pts, smooth, join_y = GUITAR_SHAPES[shape or GUITAR_SHAPE]
    NECK_END = BODY_TAIL - (join_y - 0.8) * BODY_S
    cr.set_line_join(cairo.LINE_JOIN_ROUND); cr.set_line_cap(cairo.LINE_CAP_ROUND)
    def body():
        P = [(BODY_TAIL - y * BODY_S, 470 - x * BODY_S) for x, y in pts]
        catmull(cr, P) if smooth else rpoly(cr, P, 22)
    if FINISH == "black":
        body(); cr.set_source(rad(1300, 450, 20, 340, [(0, (0.20, 0.19, 0.20)), (0.6, (0.10, 0.10, 0.11)), (1, (0.04, 0.04, 0.045))], 1270, 420)); cr.fill()  # sober black finish
    elif FINISH == "base":  # tint layer: greyscale body only
        body(); cr.set_source(rad(1300, 450, 20, 340, [(0, (1, 1, 1)), (0.6, (0.82, 0.82, 0.82)), (1, (0.55, 0.55, 0.55))], 1270, 420)); cr.fill()
        return
    cr.save(); body(); cr.clip()  # carved top: a soft dark recurve inside the edge + light crown
    body(); cr.set_source_rgba(0, 0, 0, 0.35); cr.set_line_width(60); cr.stroke()
    ellipse(cr, 1330, 430, 240, 140); cr.set_source(rad(1330, 430, 10, 250, [(0, (1, 1, 1, 0.07)), (1, (1, 1, 1, 0))])); cr.fill()
    cr.restore()
    gloss(cr, body, 1000, 250, 1590, 700, 0.12)
    body(); cr.set_source_rgb(0.88, 0.86, 0.80); cr.set_line_width(6); cr.stroke()   # thin cream binding
    body(); ink(cr, 2.5)
    def img(x, y): return (BODY_TAIL - y * BODY_S, 470 - x * BODY_S)  # body inches -> image
    # ---- strum bar: long bar in a raised black housing between neck and bridge
    hx, hy, hw, hh = NECK_END + 62, 418, 172, 100
    cr.save(); cr.translate(4, 7); rrect(cr, hx, hy, hw, hh, 18); cr.set_source_rgba(0, 0, 0, 0.45); cr.fill(); cr.restore()
    def housing(): rrect(cr, hx, hy, hw, hh, 18)
    housing(); cr.set_source(lin(0, hy, 0, hy + hh, [(0, (0.24, 0.24, 0.27)), (1, (0.04, 0.04, 0.05))])); cr.fill()
    bevel(cr, housing, 6, 0.45, 0.5, hy, hy + hh); housing(); ink(cr, 2)
    for x in (hx + 14, hx + hw - 14):
        screw(cr, x, hy + 14, 4); screw(cr, x, hy + hh - 14, 4)
    bx, by, bw, bh = hx + 28, hy + 24, hw - 56, hh - 48
    rrect(cr, bx - 4, by - 4, bw + 8, bh + 8, 14); cr.set_source_rgb(0.01, 0.01, 0.015); cr.fill()
    def bar(): rrect(cr, bx, by, bw, bh, 12)
    bar(); cr.set_source(lin(0, by, 0, by + bh, [(0, (0.95, 0.95, 0.97)), (0.35, (0.72, 0.73, 0.77)), (0.5, (0.40, 0.41, 0.45)), (0.65, (0.62, 0.63, 0.67)), (1, (0.85, 0.86, 0.89))])); cr.fill()
    bar(); ink(cr, 1.5)
    # ---- bridge + tailpiece (before the V's notch)
    b0 = hx + hw + 14
    for x0, w0 in ((b0, 20), (b0 + 36, 24)):
        rrect(cr, x0, 424, w0, 92, 8); cr.set_source(lin(x0, 0, x0 + w0, 0, CHROME)); cr.fill_preserve(); ink(cr, 1.8)
        screw(cr, x0 + w0 / 2, 418, 5); screw(cr, x0 + w0 / 2, 522, 5)
    # ---- whammy: from the tailpiece along the lower wing, kept inside the body
    w0x, w0y = b0 + 48, 512
    ex, ey = img(-4.3, 2.4)
    path = lambda: (cr.move_to(w0x, w0y), cr.curve_to(w0x + 10, w0y + 40, ex - 50, ey - 40, ex, ey))
    path(); cr.set_source_rgb(*INK); cr.set_line_width(15); cr.stroke()
    path(); cr.set_source(lin(w0x, 0, ex, 0, CHROME)); cr.set_line_width(10); cr.stroke()
    ellipse(cr, ex + 4, ey + 3, 16, 13); cr.set_source(rad(ex + 4, ey + 3, 2, 16, [(0, (0.95, 0.95, 0.95)), (1, (0.70, 0.69, 0.66))], ex, ey - 2)); cr.fill_preserve(); ink(cr, 2)
    if not hardware: return draw_neck(cr)
    # ---- controls on the upper wing: d-pad, start, select, optional button
    nx, ny = img(2.9, 8.4)
    ellipse(cr, nx + 3, ny + 6, 44, 44); cr.set_source_rgba(0, 0, 0, 0.4); cr.fill()
    def hub(): ellipse(cr, nx, ny, 42, 42)
    hub(); cr.set_source(rad(nx - 12, ny - 12, 2, 48, [(0, (0.30, 0.30, 0.33)), (1, (0.04, 0.04, 0.05))])); cr.fill()
    bevel(cr, hub, 5, 0.45, 0.5, ny - 42, ny + 42); hub(); ink(cr, 2)
    for ax, ay in ((0, -1), (0, 1), (-1, 0), (1, 0)):  # d-pad cross
        rrect(cr, nx + ax * 15 - 11, ny + ay * 15 - 11, 22, 22, 4)
        cr.set_source(lin(0, ny + ay * 15 - 11, 0, ny + ay * 15 + 11, [(0, (0.40, 0.40, 0.44)), (1, (0.10, 0.10, 0.12))])); cr.fill_preserve(); ink(cr, 1)
        cr.save(); cr.translate(nx + ax * 17, ny + ay * 17); cr.rotate(math.atan2(ay, ax))
        cr.move_to(5, 0); cr.line_to(-3, -5); cr.line_to(-3, 5); cr.close_path(); cr.set_source_rgba(1, 1, 1, 0.75); cr.fill(); cr.restore()
    rrect(cr, nx - 11, ny - 11, 22, 22, 3); cr.set_source(lin(0, ny - 11, 0, ny + 11, [(0, (0.40, 0.40, 0.44)), (1, (0.10, 0.10, 0.12))])); cr.fill()
    for (x, y), label in ((img(3.5, 5.6), "select"), (img(4.15, 4.4), "start")):  # pill buttons
        cr.save(); cr.translate(x, y); cr.rotate(-0.36)
        rrect(cr, -22, -9, 44, 18, 9); cr.set_source(lin(0, -9, 0, 9, [(0, (0.40, 0.40, 0.44)), (1, (0.05, 0.05, 0.06))])); cr.fill_preserve(); ink(cr, 1.5)
        rrect(cr, -16, -7, 32, 4, 2); cr.set_source_rgba(1, 1, 1, 0.18); cr.fill(); cr.restore()
    ox, oy = img(4.75, 3.05)  # optional button (round, chrome ring)
    cr.arc(ox + 2, oy + 4, 19, 0, 2 * math.pi); cr.set_source_rgba(0, 0, 0, 0.4); cr.fill()
    cr.arc(ox, oy, 18, 0, 2 * math.pi); cr.set_source(lin(0, oy - 18, 0, oy + 18, CHROME)); cr.fill_preserve(); ink(cr, 1.5)
    cr.arc(ox, oy, 12, 0, 2 * math.pi); cr.set_source(rad(ox - 4, oy - 4, 1, 13, [(0, (0.40, 0.40, 0.44)), (1, (0.04, 0.04, 0.05))])); cr.fill_preserve(); ink(cr, 1)
    draw_neck(cr)

def draw_neck(cr):
    # ---- neck: fretboard with grain, cream binding, frets, block inlays
    def board():
        t0, b0 = neck_y(NUT_X); t1, b1 = neck_y(NECK_END)
        cr.move_to(NUT_X, t0); cr.line_to(NECK_END, t1); cr.line_to(NECK_END, b1); cr.line_to(NUT_X, b0); cr.close_path()
    cr.save(); cr.translate(4, 9); board(); cr.set_source_rgba(0, 0, 0, 0.45); cr.fill(); cr.restore()
    board(); cr.set_source(lin(0, 425, 0, 512, [(0, (0.30, 0.17, 0.10)), (0.5, (0.18, 0.10, 0.06)), (1, (0.10, 0.05, 0.03))])); cr.fill()
    cr.save(); board(); cr.clip()
    for k in range(70):
        y = 428 + RNG.uniform(0, 84); x0 = RNG.uniform(NUT_X, NECK_END); L = RNG.uniform(80, 400)
        cr.move_to(x0, y); cr.curve_to(x0 + L / 3, y + RNG.uniform(-2, 2), x0 + 2 * L / 3, y + RNG.uniform(-2, 2), x0 + L, y + RNG.uniform(-1, 1))
        cr.set_source_rgba(0, 0, 0, RNG.uniform(0.05, 0.16)); cr.set_line_width(RNG.uniform(0.8, 2)); cr.stroke()
    cr.restore()
    t0, b0 = neck_y(NUT_X); t1, b1 = neck_y(NECK_END)
    for ya, yb in ((t0, t1), (b0, b1)):
        cr.move_to(NUT_X, ya); cr.line_to(NECK_END, yb); cr.set_source_rgb(0.95, 0.92, 0.84); cr.set_line_width(4); cr.stroke()
    board(); ink(cr, 2.5)
    # ---- 5 fret buttons in frets 1..5
    for i, c in enumerate(LANES):
        xa, xb = (NUT_X if i == 0 else fret_x(i)), fret_x(i + 1)
        t, b = neck_y((xa + xb) / 2)
        x, y, w, h = xa + 6, t + 6, xb - xa - 12, b - t - 12
        rrect(cr, x + 1, y + 4, w, h, 7); cr.set_source_rgba(0, 0, 0, 0.55); cr.fill()
        rrect(cr, x, y, w, h, 7); cr.set_source(lin(0, y, 0, y + h, [(0, shade(c, 0.45)), (0.45, c), (1, shade(c, -0.45))])); cr.fill()
        rrect(cr, x, y, w, h, 7); ink(cr, 2)
        rrect(cr, x + 5, y + 3, w - 10, h * 0.32, 5); cr.set_source(lin(0, y, 0, y + h * 0.35, [(0, (1, 1, 1, 0.55)), (1, (1, 1, 1, 0.05))])); cr.fill()
    # ---- headstock: 3+3, widening, notched end (original shape)
    def head():
        cr.move_to(NUT_X, 433); cr.line_to(215, 425); cr.line_to(70, 395)
        cr.curve_to(55, 392, 48, 400, 52, 412); cr.line_to(62, 440); cr.line_to(48, 470)
        cr.curve_to(44, 482, 50, 490, 66, 488); cr.line_to(215, 512); cr.line_to(NUT_X, 503); cr.close_path()
    cr.save(); cr.translate(4, 9); head(); cr.set_source_rgba(0, 0, 0, 0.45); cr.fill(); cr.restore()
    head(); cr.set_source(lin(0, 390, 0, 515, [(0, (0.22, 0.22, 0.25)), (1, (0.04, 0.04, 0.05))])); cr.fill()
    gloss(cr, head, 40, 380, 250, 520, 0.25); bevel(cr, head, 8, 0.4, 0.5, 390, 515)
    head(); cr.set_source_rgb(0.95, 0.92, 0.84); cr.set_line_width(4); cr.stroke(); head(); ink(cr, 2)
    for x in (100, 145, 190):  # 3 tuners per side: post inside, key outside the edge
        yt = 425 - (215 - x) * 30 / 145; yb = 512 - (215 - x) * 24 / 149
        for post_y, key_y in ((yt + 15, yt - 24), (yb - 15, yb - 1)):
            rrect(cr, x - 9, key_y, 18, 25, 7); cr.set_source(lin(x - 9, 0, x + 9, 0, CHROME)); cr.fill_preserve(); ink(cr, 1.2)
            cr.arc(x, post_y, 6, 0, 2 * math.pi); cr.set_source(rad(x - 2, post_y - 2, 1, 7, [(0, (1, 1, 1)), (1, (0.55, 0.56, 0.6))])); cr.fill_preserve(); ink(cr, 1)
    head(); cr.set_source_rgb(0.95, 0.92, 0.84); cr.set_line_width(4); cr.stroke(); head(); ink(cr, 2)
    rrect(cr, NUT_X - 6, 431, 10, 74, 3); cr.set_source_rgb(0.95, 0.92, 0.84); cr.fill_preserve(); ink(cr, 1.5)

# ================================================================ drums
def tube(cr, pts, w=14):
    def p():
        cr.move_to(*pts[0]); [cr.line_to(*q) for q in pts[1:]]
    p(); cr.set_source_rgb(*INK); cr.set_line_width(w + 5); cr.stroke()
    x0, y0 = pts[0]; x1, y1 = pts[-1]; nx, ny = -(y1 - y0), (x1 - x0); n = math.hypot(nx, ny) or 1; nx, ny = nx / n * w, ny / n * w
    p(); cr.set_source(lin((x0 + x1) / 2 - nx / 2, (y0 + y1) / 2 - ny / 2, (x0 + x1) / 2 + nx / 2, (y0 + y1) / 2 + ny / 2,
                         [(0, (0.30, 0.31, 0.34)), (0.3, (0.78, 0.80, 0.84)), (0.55, (0.30, 0.31, 0.34)), (1, (0.14, 0.14, 0.16))])); cr.set_line_width(w); cr.stroke()

def joint(cr, x, y, r=13):
    rrect(cr, x - r, y - r * 0.8, 2 * r, 1.6 * r, 5); cr.set_source(lin(0, y - r, 0, y + r, [(0, (0.30, 0.30, 0.33)), (1, (0.05, 0.05, 0.06))])); cr.fill_preserve(); ink(cr, 1.5)
    screw(cr, x + r * 0.45, y, 3.5)

def pad(cr, cx, cy, rx, ry, c, th=30):
    # body (cylinder side): rectangle + bottom ellipse, then the outline of the lower half
    side_g = lin(cx - rx, 0, cx + rx, 0, [(0, (0.04, 0.04, 0.05)), (0.3, (0.26, 0.26, 0.29)), (0.45, (0.12, 0.12, 0.14)), (1, (0.03, 0.03, 0.04))])
    cr.rectangle(cx - rx, cy, 2 * rx, th); ellipse(cr, cx, cy + th, rx, ry); cr.set_source(side_g); cr.fill()
    cr.save(); cr.rectangle(cx - rx - 5, cy + th, 2 * rx + 10, ry + 5); cr.clip(); ellipse(cr, cx, cy + th, rx, ry); ink(cr, 2.5); cr.restore()
    cr.move_to(cx - rx, cy); cr.line_to(cx - rx, cy + th); cr.move_to(cx + rx, cy); cr.line_to(cx + rx, cy + th); ink(cr, 2.5)
    cr.save(); cr.rectangle(cx - rx - 2, cy + th * 0.35, 2 * rx + 4, ry + th); cr.clip()  # thin lane-colour stripe on the side
    ellipse(cr, cx, cy + th * 0.55, rx - 1, ry); cr.set_source_rgba(*c, 0.9); cr.set_line_width(4); cr.stroke(); cr.restore()
    # top: coloured rim, then rubber
    ellipse(cr, cx, cy, rx, ry); cr.set_source(lin(0, cy - ry, 0, cy + ry, [(0, shade(c, 0.40)), (0.5, c), (1, shade(c, -0.45))])); cr.fill_preserve(); ink(cr, 2.5)
    ellipse(cr, cx, cy, rx * 0.88, ry * 0.86); cr.set_source_rgba(0, 0, 0, 0.6); cr.set_line_width(3); cr.stroke()
    ellipse(cr, cx, cy + 1, rx * 0.86, ry * 0.84)
    cr.set_source(rad(cx - rx * 0.2, cy - ry * 0.3, 4, rx * 0.95, [(0, (0.30, 0.30, 0.33)), (0.6, (0.14, 0.14, 0.16)), (1, (0.06, 0.06, 0.07))])); cr.fill()
    ellipse(cr, cx - rx * 0.15, cy - ry * 0.35, rx * 0.5, ry * 0.2); cr.set_source_rgba(1, 1, 1, 0.06); cr.fill()
    ellipse(cr, cx, cy - 1, rx, ry); cr.set_source(lin(0, cy - ry, 0, cy, [(0, (1, 1, 1, 0.5)), (1, (1, 1, 1, 0))])); cr.set_line_width(2); cr.stroke()

def cymbal(cr, cx, cy, rx, ry, c, tilt=0.0):
    cr.save(); cr.translate(cx, cy); cr.rotate(tilt)
    ellipse(cr, 6, 16, rx, ry); cr.set_source_rgba(0, 0, 0, 0.28); cr.fill()
    ellipse(cr, 0, 5, rx, ry); cr.set_source(lin(-rx, 0, rx, 0, [(0, (0.35, 0.25, 0.08)), (0.5, (0.55, 0.40, 0.14)), (1, (0.30, 0.20, 0.06))])); cr.fill_preserve(); ink(cr, 2)  # edge thickness
    ellipse(cr, 0, 0, rx, ry)
    cr.set_source(lin(-rx, -ry, rx, ry, [(0, (0.98, 0.86, 0.52)), (0.3, (0.78, 0.60, 0.24)), (0.46, (1.0, 0.93, 0.66)), (0.56, (0.70, 0.52, 0.18)), (1, (0.50, 0.36, 0.10))])); cr.fill()
    cr.save(); ellipse(cr, 0, 0, rx, ry); cr.clip()
    for k in range(4, 40):  # lathe grooves
        f = k / 40; ellipse(cr, 0, -ry * 0.08 * (1 - f), rx * f, ry * f)
        cr.set_source_rgba(0.25, 0.15, 0, 0.10 if k % 2 else 0.04); cr.set_line_width(1); cr.stroke()
    g = cairo.LinearGradient(-rx, 0, rx, 0)  # sheen
    for o, a in ((0, 0), (0.55, 0), (0.62, 0.35), (0.70, 0), (1, 0)): g.add_color_stop_rgba(o, 1, 1, 0.9, a)
    cr.set_source(g); cr.paint(); cr.restore()
    ellipse(cr, 0, 0, rx - 5, ry - 2); cr.set_source_rgb(*c); cr.set_line_width(10); cr.stroke()  # lane-coloured rubber edge
    ellipse(cr, 0, -1, rx - 5, ry - 2); cr.set_source_rgba(1, 1, 1, 0.3); cr.set_line_width(2); cr.stroke()
    ellipse(cr, 0, 0, rx, ry); ink(cr, 2.5)
    # bell, felt, nut
    ellipse(cr, 0, -ry * 0.12, rx * 0.20, ry * 0.30)
    cr.set_source(rad(-rx * 0.05, -ry * 0.25, 1, rx * 0.2, [(0, (1, 0.96, 0.78)), (1, (0.62, 0.46, 0.15))])); cr.fill_preserve(); ink(cr, 1.5)
    rrect(cr, -9, -ry * 0.35 - 10, 18, 12, 3); cr.set_source_rgb(0.12, 0.12, 0.13); cr.fill_preserve(); ink(cr, 1)
    rrect(cr, -6, -ry * 0.35 - 18, 12, 9, 2); cr.set_source(lin(-6, 0, 6, 0, CHROME)); cr.fill_preserve(); ink(cr, 1)
    cr.restore()

def kick_pedal(cr, cx, by, s=0.75, flip=False):
    """bass-drum pedal seen from its right side: base on the floor, frame post with spring,
    axle + cam, beater with felt head, chain, footboard rising from the heel hinge"""
    cr.save(); cr.translate(cx, by); cr.scale(-s if flip else s, s); cr.translate(-cx, -by)
    px, ay = cx - 120, by - 240          # frame post x, axle height
    # base plate (side profile) with rubber feet
    rrect(cr, cx - 170, by - 22, 345, 22, 8); cr.set_source(lin(0, by - 22, 0, by, [(0, (0.30, 0.30, 0.33)), (1, (0.05, 0.05, 0.06))])); cr.fill_preserve(); ink(cr, 2.5)
    for x in (cx - 150, cx + 150):
        rrect(cr, x - 20, by - 6, 40, 10, 4); cr.set_source_rgb(0.04, 0.04, 0.05); cr.fill()
    # drum-hoop clamp at the far (left) end
    rrect(cr, cx - 200, by - 70, 50, 50, 8); cr.set_source(lin(0, by - 70, 0, by - 20, [(0, (0.28, 0.28, 0.31)), (1, (0.06, 0.06, 0.07))])); cr.fill_preserve(); ink(cr, 2)
    screw(cr, cx - 175, by - 45, 7)
    # frame post + spring
    rrect(cr, px - 16, ay - 14, 32, by - 22 - ay + 14, 8)
    cr.set_source(lin(px - 16, 0, px + 16, 0, [(0, (0.10, 0.10, 0.12)), (0.4, (0.55, 0.55, 0.60)), (1, (0.08, 0.08, 0.09))])); cr.fill_preserve(); ink(cr, 2)
    sx = px + 34; cr.move_to(sx, by - 30)
    for k in range(16): cr.line_to(sx + (9 if k % 2 else -9), by - 42 - k * 9)
    cr.set_source(lin(sx - 9, 0, sx + 9, 0, CHROME)); cr.set_line_width(4.5); cr.stroke()
    rrect(cr, sx - 11, by - 190, 22, 16, 4); cr.set_source(lin(0, by - 190, 0, by - 174, CHROME)); cr.fill_preserve(); ink(cr, 1.2)
    cr.move_to(sx, by - 176); cr.line_to(px + 18, ay + 22); cr.set_source(lin(0, ay, 0, by - 176, CHROME)); cr.set_line_width(5); cr.stroke()
    # beater: shaft from the axle, tilted back toward the player, felt head on top
    hx, hy = px + 55, ay - 230
    cr.move_to(px, ay); cr.line_to(hx, hy); cr.set_source_rgb(*INK); cr.set_line_width(14); cr.stroke()
    cr.move_to(px, ay); cr.line_to(hx, hy); cr.set_source(lin(px - 8, 0, px + 8, 0, CHROME)); cr.set_line_width(9); cr.stroke()
    ang = math.atan2(hy - ay, hx - px)
    cr.save(); cr.translate(hx, hy); cr.rotate(ang + math.pi / 2)
    rrect(cr, -40, -26, 80, 52, 22)
    cr.set_source(lin(0, -26, 0, 26, [(0, (0.98, 0.97, 0.94)), (0.6, (0.84, 0.82, 0.78)), (1, (0.58, 0.56, 0.52))])); cr.fill_preserve(); ink(cr, 2.5)
    rrect(cr, -10, -28, 20, 56, 4); cr.set_source(lin(-10, 0, 10, 0, [(0, (0.25, 0.25, 0.28)), (1, (0.05, 0.05, 0.06))])); cr.fill_preserve(); ink(cr, 1.5)  # hub
    cr.restore()
    # axle hub + cam
    cr.arc(px, ay, 30, 0, 2 * math.pi); cr.set_source(rad(px - 8, ay - 8, 3, 32, [(0, (0.92, 0.92, 0.94)), (1, (0.30, 0.31, 0.35))])); cr.fill_preserve(); ink(cr, 2.5)
    for k in range(12):
        a_ = k * math.pi / 6; cr.arc(px + 30 * math.cos(a_), ay + 30 * math.sin(a_), 3.5, 0, 2 * math.pi); cr.set_source_rgb(*INK); cr.fill()
    cr.arc(px, ay, 9, 0, 2 * math.pi); cr.set_source(lin(0, ay - 9, 0, ay + 9, CHROME)); cr.fill_preserve(); ink(cr, 1.5)
    # footboard from the heel (right) up to the toe (left), chain to the cam
    toe = (cx - 85, by - 175); heel = (cx + 165, by - 48)
    cr.move_to(px + 28, ay + 8); cr.line_to(toe[0], toe[1] - 4); cr.set_source_rgb(*INK); cr.set_line_width(9); cr.stroke()
    cr.move_to(px + 28, ay + 8); cr.line_to(toe[0], toe[1] - 4); cr.set_dash([6, 4]); cr.set_source(lin(0, ay, 0, toe[1], CHROME)); cr.set_line_width(5); cr.stroke(); cr.set_dash([])
    th = 46; dx, dy = heel[0] - toe[0], heel[1] - toe[1]; n = math.hypot(dx, dy); nx, ny = -dy / n * th, dx / n * th
    def board():
        cr.move_to(*toe); cr.line_to(*heel); cr.line_to(heel[0] + nx, heel[1] + ny); cr.line_to(toe[0] + nx, toe[1] + ny); cr.close_path()
    board(); cr.set_source(lin(toe[0], toe[1], toe[0] + nx, toe[1] + ny, [(0, shade(KICK, 0.30)), (0.4, KICK), (1, shade(KICK, -0.55))])); cr.fill()
    board(); ink(cr, 2.5)
    for k in range(1, 12):  # tread on the top edge
        t = k / 12; x, y = toe[0] + dx * t, toe[1] + dy * t
        cr.move_to(x, y); cr.line_to(x - nx * 0.25 - 3, y - ny * 0.25 - 3 + 0); cr.set_source_rgba(0, 0, 0, 0.0); cr.stroke()
        cr.arc(x, y - 2, 3, 0, 2 * math.pi); cr.set_source_rgba(0.15, 0.06, 0.02, 0.8); cr.fill()
    rrect(cr, toe[0] - 14, toe[1] - 14, 28, 30, 6); cr.set_source(lin(0, toe[1] - 14, 0, toe[1] + 16, CHROME)); cr.fill_preserve(); ink(cr, 1.5)   # toe clamp
    rrect(cr, heel[0] - 30, heel[1] + 4, 56, by - 22 - heel[1] - 4, 6); cr.set_source(lin(0, heel[1], 0, by - 22, [(0, (0.28, 0.28, 0.31)), (1, (0.06, 0.06, 0.07))])); cr.fill_preserve(); ink(cr, 2)
    cr.arc(heel[0] + 4, heel[1] + 8, 15, 0, 2 * math.pi); cr.set_source(rad(heel[0], heel[1] + 4, 2, 16, [(0, (0.92, 0.92, 0.94)), (1, (0.35, 0.36, 0.40))])); cr.fill_preserve(); ink(cr, 2)  # heel hinge
    cr.restore()

def module(cr, cx, cy):
    def box():
        rrect(cr, cx - 85, cy - 48, 170, 96, 16)
    box(); cr.set_source(lin(0, cy - 48, 0, cy + 48, [(0, (0.26, 0.26, 0.29)), (1, (0.04, 0.04, 0.05))])); cr.fill()
    bevel(cr, box, 6, 0.4, 0.5, cy - 48, cy + 48); box(); ink(cr, 2.5)
    for i, c in enumerate(((0.30, 0.80, 0.40), (0.90, 0.28, 0.28), (0.30, 0.50, 1.0), (1.0, 0.80, 0.20))):
        x = cx + 38 + (0, -17, 17, 0)[i]; y = cy + (17, 0, 0, -17)[i]
        cr.arc(x, y, 9, 0, 2 * math.pi); cr.set_source(rad(x - 3, y - 3, 1, 10, [(0, shade(c, 0.5)), (1, shade(c, -0.3))])); cr.fill_preserve(); ink(cr, 1.2)
    for ax, ay in ((0, -1), (0, 1), (-1, 0), (1, 0), (0, 0)):
        rrect(cr, cx - 40 + ax * 15 - 7, cy + ay * 15 - 7, 14, 14, 3); cr.set_source_rgb(0.10, 0.10, 0.12); cr.fill_preserve(); ink(cr, 1)
    for x in (cx - 8, cx + 8):
        rrect(cr, x - 6, cy - 34, 12, 6, 3); cr.set_source(lin(0, cy - 34, 0, cy - 28, CHROME)); cr.fill()

PADS = [(445, 610, RED), (668, 520, YELLOW), (932, 520, BLUE), (1155, 610, GREEN)]

def drums(cr, pro=False):
    cr.set_line_cap(cairo.LINE_CAP_ROUND); cr.set_line_join(cairo.LINE_JOIN_ROUND)
    # frame
    tube(cr, [(350, 860), (470, 700)], 16); tube(cr, [(1250, 860), (1130, 700)], 16)
    tube(cr, [(470, 700), (1130, 700)], 18)
    tube(cr, [(800, 700), (800, 440)], 16)
    for (x, y, *_) in PADS: tube(cr, [(x, y + 40), (x + (30 if x < 800 else -30), 700)], 12)
    if pro:
        for xb, xc, yc in ((470, 400, 250), (800, 800, 160), (1130, 1200, 250)):
            tube(cr, [(xb, 700), (xc, yc + 30)], 9)
    for x in (470, 800, 1130): joint(cr, x, 700)
    for (x, y, *_) in PADS: joint(cr, x + (30 if x < 800 else -30), 700, 10)
    if pro:
        cymbal(cr, 400, 250, 175, 52, YELLOW, -0.06)
        cymbal(cr, 800, 160, 175, 52, BLUE)
        cymbal(cr, 1200, 250, 175, 52, GREEN, 0.06)
    module(cr, 800, 420)
    for cx, cy, c in sorted(PADS, key=lambda p: p[1]): pad(cr, cx, cy, 128, 50, c)
    kick_pedal(cr, 1345, 890, 0.6, flip=True)  # right side, below the green pad; pedal seen from its right side

# ================================================================ output
def with_shadow(s, dx=14, dy=22, blur=25, a=0.45):
    """put a soft blurred drop shadow under the drawing (transparent background kept)"""
    arr = np.frombuffer(s.get_data(), np.uint8).reshape(H, W, 4).astype(np.float32) / 255  # premultiplied BGRA
    al = arr[..., 3]
    M = np.float32([[1, 0, dx], [0, 1, dy]])
    sh = cv2.GaussianBlur(cv2.warpAffine(al, M, (W, H)), (0, 0), blur) * a
    out = arr.copy()
    out[..., 3] = al + sh * (1 - al)
    out = (np.clip(out, 0, 1) * 255 + 0.5).astype(np.uint8)
    return cairo.ImageSurface.create_for_data(bytearray(out.tobytes()), cairo.FORMAT_ARGB32, W, H)

def shape_options(path):
    """every body shape in GUITAR_SHAPES as a labelled 2-column sheet (half size)"""
    names = list(GUITAR_SHAPES); rows = (len(names) + 1) // 2
    sh = cairo.ImageSurface(cairo.FORMAT_ARGB32, W, rows * H // 2)
    cr = cairo.Context(sh); cr.set_source(lin(0, 0, 0, sh.get_height(), [(0, (0.13, 0.11, 0.11)), (1, (0.04, 0.04, 0.05))])); cr.paint()
    for i, n in enumerate(names):
        s = cairo.ImageSurface(cairo.FORMAT_ARGB32, W, H); guitar(cairo.Context(s), n, hardware=False); s.flush(); s = with_shadow(s)
        cr.save(); cr.translate((i % 2) * W / 2, (i // 2) * H / 2); cr.scale(0.5, 0.5); cr.set_source_surface(s, 0, 0); cr.paint(); cr.restore()
        cr.select_font_face("Bebas Neue"); cr.set_font_size(34); cr.move_to((i % 2) * W / 2 + 24, (i // 2) * H / 2 + 44)
        cr.set_source_rgb(0.95, 0.92, 0.85); cr.show_text(f"{i + 1}. {n.replace('_', ' ')}")
    sh.write_to_png(path)

def tint_layers(s):
    """split a finished drawing into base (neutral pixels as greyscale, multiplied by the kit tint)
    and overlay (coloured pixels: lane rims, cymbal brass, kick pedal; drawn untinted on top)"""
    a = np.frombuffer(s.get_data(), np.uint8).reshape(H, W, 4).astype(np.float32) / 255  # premultiplied BGRA
    al = a[..., 3:4]; rgb = np.where(al > 0, a[..., :3] / np.maximum(al, 1e-6), 0)
    mx, mn = rgb.max(-1, keepdims=True), rgb.min(-1, keepdims=True)
    sat = np.where(mx > 0.02, (mx - mn) / np.maximum(mx, 1e-6), 0)
    w = np.clip((sat - 0.18) / 0.22, 0, 1)                      # 0 neutral .. 1 coloured
    lum = (rgb * np.array([0.114, 0.587, 0.299])).sum(-1, keepdims=True)  # BGR weights
    def surf(c, alpha):
        pm = np.concatenate([c * alpha, alpha], -1)
        d = (np.clip(pm, 0, 1) * 255 + 0.5).astype(np.uint8)
        return cairo.ImageSurface.create_for_data(bytearray(d.tobytes()), cairo.FORMAT_ARGB32, W, H)
    return surf(np.repeat(lum, 3, -1), al * (1 - w)), surf(rgb, al * w)

def guitar_layers():
    """base: the body in greyscale (multiplied by the tint); overlay: everything else untinted,
    with the drop shadow kept only outside the guitar"""
    global FINISH
    layers = {}
    for mode in ("base", "none"):
        FINISH = mode
        s = cairo.ImageSurface(cairo.FORMAT_ARGB32, W, H); guitar(cairo.Context(s)); s.flush(); layers[mode] = s
    FINISH = "black"
    b = np.frombuffer(layers["base"].get_data(), np.uint8).reshape(H, W, 4).astype(np.float32) / 255
    o = np.frombuffer(layers["none"].get_data(), np.uint8).reshape(H, W, 4).astype(np.float32) / 255
    union = b[..., 3] + o[..., 3] * (1 - b[..., 3])
    sh = cv2.GaussianBlur(cv2.warpAffine(union, np.float32([[1, 0, 14], [0, 1, 22]]), (W, H)), (0, 0), 25) * 0.45
    o2 = o.copy(); o2[..., 3] = o[..., 3] + sh * (1 - union)  # premultiplied black shadow: rgb stays
    out = []
    for arr in (b, o2):
        d = (np.clip(arr, 0, 1) * 255 + 0.5).astype(np.uint8)
        out.append(cairo.ImageSurface.create_for_data(bytearray(d.tobytes()), cairo.FORMAT_ARGB32, W, H))
    return out

def main(out, preview=None):
    """out/instruments: the guitar; out/controllers: drums + pro drums with base/overlay tint layers"""
    inst, ctrl = os.path.join(out, "instruments"), os.path.join(out, "controllers")
    os.makedirs(inst, exist_ok=True); os.makedirs(ctrl, exist_ok=True)
    surfs = {}
    for name, fn in (("guitar", guitar), ("drums", lambda c: drums(c, False)), ("pro_drums", lambda c: drums(c, True))):
        s = cairo.ImageSurface(cairo.FORMAT_ARGB32, W, H); fn(cairo.Context(s)); s.flush()
        s = with_shadow(s); surfs[name] = s
        if name == "guitar":
            s.write_to_png(os.path.join(inst, "gd00_instrument_guitar.png"))
            b, o = guitar_layers()
            b.write_to_png(os.path.join(inst, "gd00_instrument_guitar_base.png")); o.write_to_png(os.path.join(inst, "gd00_instrument_guitar_overlay.png"))
            continue
        s.write_to_png(os.path.join(ctrl, f"gd00_controller_{name}.png"))
        b, o = tint_layers(s)
        b.write_to_png(os.path.join(ctrl, f"gd00_controller_{name}_base.png")); o.write_to_png(os.path.join(ctrl, f"gd00_controller_{name}_overlay.png"))
    if preview:
        sh = cairo.ImageSurface(cairo.FORMAT_ARGB32, W, H + 30)
        cr = cairo.Context(sh); cr.set_source(lin(0, 0, 0, sh.get_height(), [(0, (0.13, 0.11, 0.11)), (1, (0.04, 0.04, 0.05))])); cr.paint()
        cr.save(); cr.translate(W / 4, 0); cr.scale(0.5, 0.5); cr.set_source_surface(surfs["guitar"], 0, 0); cr.paint(); cr.restore()
        for i, k in enumerate(("drums", "pro_drums")):
            cr.save(); cr.translate(i * W / 2, H / 2 + 30); cr.scale(0.5, 0.5); cr.set_source_surface(surfs[k], 0, 0); cr.paint(); cr.restore()
        sh.write_to_png(preview)

if __name__ == "__main__":
    if len(sys.argv) > 2 and sys.argv[2] == "shapes": shape_options(os.path.join(sys.argv[1], "gd00_guitar_shapes.png"))
    else: main(sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else None)
