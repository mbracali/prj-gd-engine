#!/usr/bin/env python3
"""Guitar Dream note gems (gd-game-00): kinds in KINDS (note = white bar, hopo = groove).
Per kind: gd00_<kind>_default.png (neutral gem) and the tint layers
  gd00_<kind>_base.png * lane colour (greyscale slab), then gd00_<kind>_overlay.png untinted.
Usage: make_gems.py <out_dir> [defaults | all | compare | bars | drums | drumspreview]
  defaults (default): default + base + overlay per kind; all: + lane PNGs, preview"""
import math, os, sys
import numpy as np
import cairocffi as cairo

W, H = 256, 120
PREVIEW = {  # default lane tints (preview + pre-tinted PNGs); the engine can use its own
    "green": (0.20, 0.72, 0.34), "red": (0.86, 0.20, 0.20), "yellow": (0.95, 0.78, 0.22),
    "blue": (0.22, 0.48, 0.92), "orange": (0.95, 0.50, 0.16),
}
X, Y, SW, SH, R, DEPTH = 16, 20, 224, 58, 22, 14
CX, CY = W / 2, Y + SH / 2 + 1

def rrect(cr, x, y, w, h, r):
    cr.new_sub_path()
    cr.arc(x + w - r, y + r, r, -math.pi / 2, 0); cr.arc(x + w - r, y + h - r, r, 0, math.pi / 2)
    cr.arc(x + r, y + h - r, r, math.pi / 2, math.pi); cr.arc(x + r, y + r, r, math.pi, 3 * math.pi / 2)
    cr.close_path()

def ellipse(cr, cx, cy, rx, ry):
    cr.save(); cr.translate(cx, cy); cr.scale(rx, ry); cr.arc(0, 0, 1, 0, 2 * math.pi); cr.restore()

def lin(y0, y1, stops, x0=0, x1=0):
    g = cairo.LinearGradient(x0, y0, x1, y1)
    for off, v, a in stops:
        g.add_color_stop_rgba(off, *((v,) * 3 if isinstance(v, (int, float)) else v), a)
    return g

def surface():
    s = cairo.ImageSurface(cairo.FORMAT_ARGB32, W, H); return s, cairo.Context(s)

def rpoly(cr, pts, r):  # polygon with rounded corners
    n = len(pts)
    for i in range(n):
        p0, p1, p2 = pts[i - 1], pts[i], pts[(i + 1) % n]
        d0 = math.hypot(p1[0] - p0[0], p1[1] - p0[1]); d2 = math.hypot(p2[0] - p1[0], p2[1] - p1[1])
        k0, k2 = min(r / d0, 0.5), min(r / d2, 0.5)
        a = (p1[0] + (p0[0] - p1[0]) * k0, p1[1] + (p0[1] - p1[1]) * k0)
        c = (p1[0] + (p2[0] - p1[0]) * k2, p1[1] + (p2[1] - p1[1]) * k2)
        (cr.move_to if i == 0 else cr.line_to)(*a); cr.curve_to(*p1, *p1, *c)
    cr.close_path()

def hexbody(cr, x, y, w, h, r):  # cymbal outline: pointed ends
    p = min(SH * 0.9, SW / 4)  # fixed by the gem size so shadows and insets keep the same slant
    cr.new_sub_path(); rpoly(cr, [(x, y + h / 2), (x + p, y), (x + w - p, y), (x + w, y + h / 2), (x + w - p, y + h), (x + p, y + h)], max(r * 0.35, 3))

BODY = rrect

def draw_base(cr):  # greyscale luminance; the tint multiplies it
    BODY(cr, X, Y + DEPTH, SW, SH, R)                      # slab side
    cr.set_source(lin(Y + DEPTH, Y + DEPTH + SH, [(0, 0.30, 1), (1, 0.14, 1)])); cr.fill()
    BODY(cr, X, Y, SW, SH, R)                              # top face
    cr.set_source(lin(Y, Y + SH, [(0, 0.92, 1), (0.5, 0.72, 1), (1, 0.50, 1)])); cr.fill()
    PATTERNS[PATTERN][0](cr)

def draw_overlay(cr):  # untinted detail
    cr.save(); cr.rectangle(0, Y + SH * 0.5, W, H); cr.clip()  # shadow only below the gem
    for i in range(8):                                      # soft contact shadow
        BODY(cr, X - i + 4, Y + DEPTH + 4 - i * 0.5, SW + 2 * i - 8, SH + i, R + i)
        cr.set_source_rgba(0, 0, 0, 0.035); cr.fill()
    cr.restore()
    cr.save(); cr.set_operator(cairo.OPERATOR_CLEAR)       # shadow only outside the slab
    for d in range(0, DEPTH + 1): BODY(cr, X, Y + d, SW, SH, R); cr.fill()
    cr.restore()
    BODY(cr, X, Y + DEPTH, SW, SH, R)                      # side edge
    cr.set_source_rgba(0, 0, 0, 0.55); cr.set_line_width(1.5); cr.stroke()
    cr.save(); cr.set_operator(cairo.OPERATOR_CLEAR)       # hide the side edge behind the top face
    BODY(cr, X, Y, SW, SH, R); cr.fill(); cr.restore()
    BODY(cr, X, Y, SW, SH, R)                              # top edge, lit from above
    cr.set_source(lin(Y, Y + SH, [(0, 1, 0.55), (0.35, 1, 0.08), (1, 0, 0.45)])); cr.set_line_width(1.5); cr.stroke()
    cr.save(); BODY(cr, X, Y, SW, SH, R); cr.clip()        # gloss stays inside the top face
    BODY(cr, X + 10, Y + 3, SW - 20, SH * 0.42, R - 10)    # restrained gloss
    cr.set_source(lin(Y + 3, Y + 3 + SH * 0.42, [(0, 1, 0.22), (1, 1, 0.0)])); cr.fill(); cr.restore()
    if BODY is rrect:
        rrect(cr, X + 2, Y + SH - 14, SW - 4, 12, 10)      # bottom occlusion
        cr.set_source(lin(Y + SH - 14, Y + SH, [(0, 0, 0.0), (1, 0, 0.25)])); cr.fill()
    PATTERNS[PATTERN][1](cr)


# ---- centre patterns: (base part, tinted) and (overlay part, untinted) ----
def poly(cr, pts):
    cr.move_to(*pts[0]); [cr.line_to(*p) for p in pts[1:]]; cr.close_path()

def ring_base(cr):
    ellipse(cr, CX, CY + 1, 42, 25)
    cr.set_source(lin(CY - 25, CY + 26, [(0, 0.38, 1), (0.6, 0.70, 1), (1, 0.85, 1)])); cr.fill()

def ring_over(cr):
    # metal rim: ring between 54x33 and 42x25, brushed steel
    cr.save(); cr.set_fill_rule(cairo.FILL_RULE_EVEN_ODD)
    ellipse(cr, CX, CY + 3, 56, 35); cr.set_source_rgba(0, 0, 0, 0.30); cr.fill()
    ellipse(cr, CX, CY, 54, 33); ellipse(cr, CX, CY + 1, 42, 25)
    cr.set_source(lin(CY - 33, CY + 33, [(0, 0.86, 1), (0.30, 0.58, 1), (0.50, 0.40, 1),
                                         (0.62, 0.70, 1), (1, 0.28, 1)])); cr.fill()
    cr.restore()
    ellipse(cr, CX, CY, 54, 33); cr.set_source_rgba(0, 0, 0, 0.6); cr.set_line_width(1.2); cr.stroke()
    ellipse(cr, CX, CY + 1, 42, 25); cr.set_source_rgba(0, 0, 0, 0.5); cr.set_line_width(1); cr.stroke()
    ellipse(cr, CX, CY - 1, 52, 31)                         # rim catch-light
    cr.set_source(lin(CY - 31, CY, [(0, 1, 0.45), (1, 1, 0.0)])); cr.set_line_width(1); cr.stroke()
    # cap: smoked chrome dome
    ellipse(cr, CX, CY + 2, 24, 14); cr.set_source_rgba(0, 0, 0, 0.35); cr.fill()
    ellipse(cr, CX, CY - 1, 23, 13.5)
    cr.set_source(lin(CY - 15, CY + 13, [(0, 0.80, 1), (0.45, 0.48, 1), (0.55, 0.26, 1), (1, 0.55, 1)])); cr.fill_preserve()
    cr.set_source_rgba(0, 0, 0, 0.6); cr.set_line_width(1); cr.stroke()
    ellipse(cr, CX - 5, CY - 7, 10, 3.2); cr.set_source_rgba(1, 1, 1, 0.55); cr.fill()


def none_base(cr): pass
def plain_over(cr):  # faceted top: a soft ridge along the slab
    rrect(cr, X + 14, CY - 2, SW - 28, 4, 2)
    cr.set_source(lin(CY - 2, CY + 2, [(0, 1, 0.18), (1, 0, 0.12)])); cr.fill()

def groove_base(cr):  # recessed channel across the slab
    rrect(cr, X + 22, CY - 7, SW - 44, 14, 7)
    cr.set_source(lin(CY - 7, CY + 7, [(0, 0.30, 1), (1, 0.62, 1)])); cr.fill()
def groove_over(cr):
    rrect(cr, X + 22, CY - 7, SW - 44, 14, 7)
    cr.set_source(lin(CY - 7, CY + 7, [(0, 0, 0.55), (0.5, 0, 0.0), (1, 1, 0.35)])); cr.set_line_width(1.2); cr.stroke()

BAR_STYLES = {  # name: (gradient stops top->bottom, outline alpha, highlight alpha, glow rgba or None)
    "steel":    ([(0, 0.90), (0.45, 0.55), (0.55, 0.35), (1, 0.62)], 0.6, 0.45, None),
    "chrome":   ([(0, 1.00), (0.40, 0.85), (0.50, 0.30), (0.62, 0.70), (1, 0.95)], 0.85, 0.9, None),
    "white":    ([(0, 1.00), (0.5, 0.96), (1, 0.82)], 0.7, 0.0, (1, 1, 1, 0.35)),
    "gunmetal": ([(0, 0.35), (0.45, 0.16), (0.55, 0.08), (1, 0.22)], 0.9, 0.0, None),
    "gold":     ([(0, (1.0, 0.93, 0.62)), (0.45, (0.85, 0.66, 0.22)), (0.55, (0.62, 0.44, 0.10)), (1, (0.95, 0.80, 0.40))], 0.75, 0.6, None),
    "inkline":  ([(0, 0.12), (1, 0.04)], 0.9, 0.0, None),
}
BAR_STYLE = "white"
BAR_H = 16

def bar_over(cr):  # raised strip; look set by BAR_STYLE
    stops, oa, ha, glow = BAR_STYLES[BAR_STYLE]
    x, w, y, h = X + 28, SW - 56, CY - BAR_H / 2 - 2, BAR_H
    if glow:
        for k in range(6):
            rrect(cr, x - k * 1.5, y - k * 1.5, w + k * 3, h + k * 3, h / 2 + k * 1.5)
            cr.set_source_rgba(*glow[:3], glow[3] / 6); cr.fill()
    rrect(cr, x, y + 3, w, h, h / 2); cr.set_source_rgba(0, 0, 0, 0.40); cr.fill()
    rrect(cr, x, y, w, h, h / 2)
    g = cairo.LinearGradient(0, y, 0, y + h)
    for o, v in stops: g.add_color_stop_rgb(o, *((v,) * 3 if isinstance(v, (int, float)) else v))
    cr.set_source(g); cr.fill_preserve()
    cr.set_source_rgba(0, 0, 0, oa); cr.set_line_width(1.2); cr.stroke()
    if BAR_STYLE == "inkline":  # dark slot with a bright core line
        rrect(cr, x + 8, y + h / 2 - 1.5, w - 16, 3, 1.5); cr.set_source_rgba(1, 1, 1, 0.9); cr.fill()
    if ha:
        rrect(cr, x + 8, y + 1.5, w - 16, 3, 1.5); cr.set_source_rgba(1, 1, 1, ha); cr.fill()

DIA = [(CX, CY - 26), (CX + 44, CY), (CX, CY + 26), (CX - 44, CY)]
DIA_IN = [(CX, CY - 17), (CX + 29, CY), (CX, CY + 17), (CX - 29, CY)]
def diamond_base(cr):
    poly(cr, DIA_IN); cr.set_source(lin(CY - 17, CY + 17, [(0, 0.36, 1), (1, 0.80, 1)])); cr.fill()
def diamond_over(cr):
    cr.save(); cr.set_fill_rule(cairo.FILL_RULE_EVEN_ODD)
    cr.translate(0, 3); poly(cr, DIA); cr.set_source_rgba(0, 0, 0, 0.3); cr.fill(); cr.translate(0, -3)
    poly(cr, DIA); poly(cr, DIA_IN)
    cr.set_source(lin(CY - 26, CY + 26, [(0, 0.88, 1), (0.48, 0.45, 1), (0.52, 0.68, 1), (1, 0.30, 1)])); cr.fill(); cr.restore()
    poly(cr, DIA); cr.set_source_rgba(0, 0, 0, 0.6); cr.set_line_width(1.1); cr.stroke()
    poly(cr, DIA_IN); cr.set_source_rgba(0, 0, 0, 0.5); cr.set_line_width(1); cr.stroke()
    cr.move_to(CX - 40, CY - 1); cr.line_to(CX, CY - 24); cr.line_to(CX + 40, CY - 1)
    cr.set_source_rgba(1, 1, 1, 0.35); cr.set_line_width(1); cr.stroke()

def ridges_over(cr):  # three vertical grip ridges
    for dx in (-26, 0, 26):
        x = CX + dx
        rrect(cr, x - 5, CY - 20, 10, 42, 5); cr.set_source_rgba(0, 0, 0, 0.30); cr.fill()
        rrect(cr, x - 5, CY - 23, 10, 42, 5)
        g = cairo.LinearGradient(x - 5, 0, x + 5, 0)
        for o, v in ((0, 0.92), (0.4, 0.62), (0.6, 0.42), (1, 0.30)): g.add_color_stop_rgb(o, v, v, v)
        cr.set_source(g); cr.fill_preserve(); cr.set_source_rgba(0, 0, 0, 0.55); cr.set_line_width(1); cr.stroke()

def hexpts(rx, ry):
    return [(CX + rx * math.cos(a), CY + ry * math.sin(a)) for a in (math.pi / 3 * k for k in range(6))]
def hex_base(cr):
    poly(cr, hexpts(30, 18)); cr.set_source(lin(CY - 18, CY + 18, [(0, 0.36, 1), (1, 0.82, 1)])); cr.fill()
def hex_over(cr):
    cr.save(); cr.set_fill_rule(cairo.FILL_RULE_EVEN_ODD)
    cr.translate(0, 3); poly(cr, hexpts(44, 28)); cr.set_source_rgba(0, 0, 0, 0.3); cr.fill(); cr.translate(0, -3)
    poly(cr, hexpts(44, 28)); poly(cr, hexpts(30, 18))
    cr.set_source(lin(CY - 28, CY + 28, [(0, 0.88, 1), (0.45, 0.48, 1), (0.55, 0.66, 1), (1, 0.30, 1)])); cr.fill(); cr.restore()
    poly(cr, hexpts(44, 28)); cr.set_source_rgba(0, 0, 0, 0.6); cr.set_line_width(1.1); cr.stroke()
    poly(cr, hexpts(30, 18)); cr.set_source_rgba(0, 0, 0, 0.5); cr.set_line_width(1); cr.stroke()

PATTERNS = {
    "ring": (ring_base, ring_over), "plain": (none_base, plain_over), "groove": (groove_base, groove_over),
    "bar": (none_base, bar_over), "diamond": (diamond_base, diamond_over),
    "ridges": (none_base, ridges_over), "hex": (hex_base, hex_over),
}
PATTERN = "ring"


# ---- drums ----
def blank_over(cr): pass

def metal(y0, y1, k=1.0):
    return lin(y0, y1, [(0, 1.0 * k, 1), (0.45, 0.72 * k, 1), (0.55, 0.50 * k, 1), (1, 0.82 * k, 1)])

def bell_over(cr):  # small chrome bell in the centre
    rx, ry = min(20, SW * 0.09), min(9, SH * 0.2)
    ellipse(cr, CX, CY + 2, rx, ry); cr.set_source_rgba(0, 0, 0, 0.35); cr.fill()
    ellipse(cr, CX, CY - 1, rx, ry); cr.set_source(metal(CY - 1 - ry, CY - 1 + ry)); cr.fill_preserve()
    cr.set_source_rgba(0, 0, 0, 0.6); cr.set_line_width(1); cr.stroke()
    ellipse(cr, CX - rx * 0.25, CY - 1 - ry * 0.45, rx * 0.45, ry * 0.25); cr.set_source_rgba(1, 1, 1, 0.8); cr.fill()

def ridge_over(cr):  # two planes meeting at a lit ridge, plus the bell
    cr.save(); BODY(cr, X + 1, Y + 1, SW - 2, SH - 2, R); cr.clip()
    cr.rectangle(X, CY, SW, SH); cr.set_source_rgba(0, 0, 0, 0.18); cr.fill()      # lower plane darker
    cr.move_to(X, CY); cr.line_to(X + SW, CY); cr.set_source_rgba(1, 1, 1, 0.55); cr.set_line_width(1.5); cr.stroke()
    cr.restore(); bell_over(cr)

def rim_over(cr):  # bright metal edge following the body, plus the bell
    BODY(cr, X + 3, Y + 3, SW - 6, SH - 6, max(R - 3, 2))
    cr.set_source(metal(Y, Y + SH, 1.0)); cr.set_line_width(5); cr.stroke()
    BODY(cr, X + 3, Y + 3, SW - 6, SH - 6, max(R - 3, 2))
    cr.set_source_rgba(0, 0, 0, 0.35); cr.set_line_width(0.8); cr.stroke()
    bell_over(cr)

def caps_over(cr):  # kick: chrome end caps + fine centre line
    cw = 46
    for x0, side in ((X, 0), (X + SW - cw, 1)):
        cr.save(); rrect(cr, X, Y, SW, SH, R); cr.clip()
        cr.rectangle(x0, Y, cw, SH); cr.set_source(metal(Y, Y + SH)); cr.fill()
        cr.move_to(x0 + (cw if side == 0 else 0), Y); cr.line_to(x0 + (cw if side == 0 else 0), Y + SH)
        cr.set_source_rgba(0, 0, 0, 0.6); cr.set_line_width(1.2); cr.stroke(); cr.restore()
    rrect(cr, X + cw + 20, CY - 2, SW - 2 * cw - 40, 3, 1.5); cr.set_source_rgba(1, 1, 1, 0.6); cr.fill()

def gold(y0, y1):
    return lin(y0, y1, [(0, (0.86, 0.68, 0.30), 1), (0.45, (0.62, 0.44, 0.12), 1), (0.55, (0.44, 0.29, 0.06), 1), (1, (0.70, 0.52, 0.20), 1)])  # dark antique gold

def gold_rim(cr, w):
    BODY(cr, X + w / 2 + 0.5, Y + w / 2 + 0.5, SW - w - 1, SH - w - 1, max(R - w / 2, 2))
    cr.set_source(gold(Y, Y + SH)); cr.set_line_width(w); cr.stroke()
    for d in (0.5, w + 0.5):  # dark hairlines on both sides of the band
        BODY(cr, X + d, Y + d, SW - 2 * d, SH - 2 * d, max(R - d, 2))
        cr.set_source_rgba(0.16, 0.09, 0, 0.75); cr.set_line_width(1.0); cr.stroke()

GOLD_W = 11
def cym_gold_over(cr): gold_rim(cr, GOLD_W)
def cym_gold_thick_over(cr): gold_rim(cr, GOLD_W + 3)
def cym_gold_bar_over(cr):
    gold_rim(cr, GOLD_W); bar_over(cr)

PATTERNS.update({"cym_gold": (none_base, cym_gold_over), "cym_gold_thick": (none_base, cym_gold_thick_over),
                 "cym_gold_bar": (none_base, cym_gold_bar_over)})
PATTERNS.update({"pad": (none_base, blank_over), "cym_ridge": (none_base, ridge_over),
                 "cym_rim": (none_base, rim_over), "kick_bar": (none_base, bar_over),
                 "kick_caps": (none_base, caps_over), "kick_ridge": (none_base, ridge_over)})
# name: (pattern, body)
DRUMS = {"pad": ("pad", rrect), "cymbal": ("cym_gold_thick", rrect)}  # cymbal chosen 12-16: 14 px dark gold border
CYMBALS = {}  # candidates shown only in the drums preview
KICKS = {"kick": ("kick_caps", rrect)}  # chosen 12-16: chrome end caps
KICK_GEOM = (1280, 76, (16, 14, 1248, 32, 14, 12))  # W, H, (X, Y, SW, SH, R, DEPTH): spans 5 lanes
KICK_TINT = (0.62, 0.36, 0.86)

def set_geom(w, h, g):
    global W, H, X, Y, SW, SH, R, DEPTH, CX, CY
    W, H = w, h; X, Y, SW, SH, R, DEPTH = g; CX, CY = W / 2, Y + SH / 2 + 1

def write_kind(out, name, pat, body):  # out None: render only
    global BODY; BODY = body
    sb, so = render(pat); base, over = arr(sb), arr(so); BODY = rrect
    if out is None: return base, over
    sb.write_to_png(os.path.join(out, f"gd00_drum_{name}_base.png"))
    so.write_to_png(os.path.join(out, f"gd00_drum_{name}_overlay.png"))
    return base, over

def drums(out, preview=None):  # drum assets (base + overlay); preview: also a sheet with the cymbal candidates
    global BAR_H
    saved = (W, H, (X, Y, SW, SH, R, DEPTH))
    rows = [write_kind(out, n, p, b) for n, (p, b) in DRUMS.items()]
    rows += [write_kind(None, n, p, b) for n, (p, b) in CYMBALS.items()]
    set_geom(*KICK_GEOM); BAR_H = 12
    kicks = [to_surface(composite(*write_kind(out, n, p, b), KICK_TINT)) for n, (p, b) in KICKS.items()]
    kw, kh = W, H; set_geom(*saved); BAR_H = 16
    if not preview: return
    pad = 24
    sh = cairo.ImageSurface(cairo.FORMAT_ARGB32, pad + len(PREVIEW) * (W + pad), pad + len(rows) * (H + pad) + len(kicks) * (kh + pad))
    cr = cairo.Context(sh)
    cr.set_source(lin(0, sh.get_height(), [(0, (0.09, 0.09, 0.11), 1), (1, (0.03, 0.03, 0.04), 1)])); cr.paint()
    for r, (base, over) in enumerate(rows):
        for i, t in enumerate(PREVIEW.values()):
            cr.set_source_surface(to_surface(composite(base, over, t)), pad + i * (W + pad), pad + r * (H + pad)); cr.paint()
    y0 = pad + len(rows) * (H + pad)
    for k, ks in enumerate(kicks):
        cr.set_source_surface(ks, (sh.get_width() - kw) / 2, y0 + k * (kh + pad)); cr.paint()
    sh.write_to_png(preview)

def arr(s):  # premultiplied BGRA -> float RGBA straight
    a = np.frombuffer(s.get_data(), np.uint8).reshape(H, W, 4).astype(np.float32) / 255
    rgb, al = a[..., 2::-1], a[..., 3:4]
    return np.where(al > 0, rgb / np.maximum(al, 1e-6), 0), al

def composite(base, over, tint):
    (b, ba), (o, oa) = base, over
    rgb = b * np.array(tint, np.float32)
    out_a = oa + ba * (1 - oa)
    out = (o * oa + rgb * ba * (1 - oa)) / np.maximum(out_a, 1e-6)
    return np.concatenate([out, out_a], -1)

def to_surface(img):
    rgb, a = img[..., :3] * img[..., 3:4], img[..., 3:4]
    bgra = np.concatenate([rgb[..., ::-1], a], -1)
    data = np.ascontiguousarray((np.clip(bgra, 0, 1) * 255 + 0.5).astype(np.uint8))
    return cairo.ImageSurface.create_for_data(bytearray(data.tobytes()), cairo.FORMAT_ARGB32, W, H)

def render(pattern):
    global PATTERN; PATTERN = pattern
    sb, cb = surface(); draw_base(cb)
    so, co = surface(); draw_overlay(co)
    return sb, so

def sheet(rows, path):  # rows: list of (base, over) arrays; columns: PREVIEW tints
    pad = 24
    sh = cairo.ImageSurface(cairo.FORMAT_ARGB32, pad + len(PREVIEW) * (W + pad), pad + len(rows) * (H + pad))
    cr = cairo.Context(sh)
    cr.set_source(lin(0, sh.get_height(), [(0, (0.09, 0.09, 0.11), 1), (1, (0.03, 0.03, 0.04), 1)])); cr.paint()
    for r, (base, over) in enumerate(rows):
        for i, t in enumerate(PREVIEW.values()):
            cr.set_source_surface(to_surface(composite(base, over, t)), pad + i * (W + pad), pad + r * (H + pad)); cr.paint()
    sh.write_to_png(path)

KINDS = {"note": "bar", "hopo": "groove"}  # gem kind -> centre pattern

def main(out, mode="defaults"):
    os.makedirs(out, exist_ok=True)
    global BAR_STYLE, BAR_H
    if mode == "drums": drums(out); return
    if mode == "drumspreview": drums(out, os.path.join(out, "gd00_drums_preview.png")); return
    if mode == "bars":  # strum-note bar variations, one row each
        rows = []
        for st in BAR_STYLES:
            BAR_STYLE, BAR_H = st, 16
            sb, so = render("bar"); rows.append((arr(sb), arr(so)))
        BAR_STYLE, BAR_H = "white", 16
        sheet(rows, os.path.join(out, "gd00_notes_bars.png")); return
    names = list(PATTERNS) if mode == "compare" else KINDS
    rows = []
    for name in names:
        sb, so = render(name if mode == "compare" else KINDS[name])
        base, over = arr(sb), arr(so); rows.append((base, over))
        if mode == "compare": continue
        to_surface(composite(base, over, (1, 1, 1))).write_to_png(os.path.join(out, f"gd00_{name}_default.png"))
        sb.write_to_png(os.path.join(out, f"gd00_{name}_base.png"))
        so.write_to_png(os.path.join(out, f"gd00_{name}_overlay.png"))
        if mode == "defaults": continue
        for lane, t in PREVIEW.items():  # pre-tinted gem per lane colour
            to_surface(composite(base, over, t)).write_to_png(os.path.join(out, f"gd00_{name}_{lane}.png"))
    if mode != "defaults":
        sheet(rows, os.path.join(out, "gd00_notes_patterns.png" if mode == "compare" else "gd00_notes_preview.png"))

if __name__ == "__main__":
    main(*sys.argv[1:3])
