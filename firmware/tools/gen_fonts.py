#!/usr/bin/env python3
"""Generates src/fonts.h: antialiased glyphs, 4 bits per pixel.

Usage: gen_fonts.py <folder of the Inter .otf files> <DejaVuSansMono.ttf> > src/fonts.h
Inter: SIL Open Font License 1.1. DejaVu Sans Mono: Bitstream Vera license. The icons are drawn below.
"""
import math, sys
from PIL import Image, ImageDraw, ImageFont
inter, mono = sys.argv[1:3]
LATIN = [c for c in range(0x20, 0x7F)] + [c for c in range(0xA0, 0x100)]
FONTS = [("small", f"{inter}/Inter-Medium.otf", 16, LATIN), ("medium", f"{inter}/Inter-SemiBold.otf", 21, LATIN),
         ("big", f"{inter}/Inter-SemiBold.otf", 60, [ord(c) for c in "0123456789%- :."])]
MONO_W, MONO_H, MONO_SIZE = 8, 16, 13

# ---------------------------------------------------------------- icons: 36 x 36, drawn 8 times larger then reduced
N, K = 36, 8
def icon(draw):
    im = Image.new("L", (N * K, N * K), 0); d = ImageDraw.Draw(im)
    s = lambda *p: [tuple(v * K for v in q) for q in p]
    class P:
        def line(self, *p, w=3, f=255):
            d.line(s(*p), fill=f, width=w * K, joint="curve")
            for x, y in (p[0], p[-1]): self.dot(x, y, w / 2, f)
        def dot(self, x, y, r, f=255): d.ellipse([(x - r) * K, (y - r) * K, (x + r) * K, (y + r) * K], fill=f)
        def ring(self, x, y, r, w=3): d.ellipse([(x - r) * K, (y - r) * K, (x + r) * K, (y + r) * K], outline=255, width=w * K)
        def arc(self, x, y, r, a, b, w=3): d.arc([(x - r) * K, (y - r) * K, (x + r) * K, (y + r) * K], a, b, fill=255, width=w * K)
        def box(self, x0, y0, x1, y1, r=3, w=3): d.rounded_rectangle([x0 * K, y0 * K, x1 * K, y1 * K], r * K, outline=255, width=w * K)
        def fill(self, x0, y0, x1, y1, r=1, f=255): d.rounded_rectangle([x0 * K, y0 * K, x1 * K, y1 * K], r * K, fill=f)
        def poly(self, *p, f=255): d.polygon(s(*p), fill=f)
    draw(P()); return im.resize((N, N), Image.LANCZOS)
def gear(p):
    for i in range(8):
        a = i * math.pi / 4; p.line((18 + 9 * math.cos(a), 18 + 9 * math.sin(a)), (18 + 13.5 * math.cos(a), 18 + 13.5 * math.sin(a)), w=5)
    p.ring(18, 18, 11, 5)
def wifi(p):
    for r in (20, 13, 6.5): p.arc(18, 28, r, 225, 315)
    p.dot(18, 28, 2.5)
def snake(p): p.line((6, 28), (14, 28), (14, 18), (22, 18), (22, 8), (28, 8), w=5); p.dot(29, 24, 3)
def wrench(p): p.line((8, 28), (21, 15), w=5); p.arc(25, 11, 7.5, 0, 270, 4)
ICONS = [                                            # the order is icon_t in gfx.h
    ("LINUX", lambda p: (p.box(4, 6, 32, 25), p.line((12, 31), (24, 31)), p.line((18, 25), (18, 31)))),
    ("START", lambda p: p.poly((11, 6), (30, 18), (11, 30))),
    ("STOP", lambda p: (p.arc(18, 19, 12, 300, 240, 4), p.line((18, 5), (18, 17), w=4))),
    ("RESTART", lambda p: (p.arc(18, 18, 12, 310, 230, 4), p.poly((21, 3), (30, 9), (21, 15)))),
    ("GEAR", gear), ("WIFI", wifi),
    ("INFO", lambda p: (p.ring(18, 18, 14), p.dot(18, 11, 2.2), p.line((18, 17), (18, 25)))),
    ("CONSOLE", lambda p: (p.box(4, 6, 32, 30), p.line((10, 13), (15, 18), (10, 23)), p.line((18, 23), (25, 23)))),
    ("POWER", lambda p: p.poly((21, 3), (8, 20), (17, 20), (14, 33), (28, 15), (19, 15))),
    ("CHIP", lambda p: (p.box(9, 9, 27, 27, 2), p.fill(15, 15, 21, 21), [(p.line((x, 4), (x, 9), w=2), p.line((x, 27), (x, 32), w=2), p.line((4, x), (9, x), w=2), p.line((27, x), (32, x), w=2)) for x in (13, 18, 23)])),
    ("PLUG", lambda p: (p.line((13, 4), (13, 12)), p.line((23, 4), (23, 12)), p.fill(8, 11, 28, 16, 2), p.fill(10, 12, 26, 23, 6), p.line((18, 22), (18, 32)))),
    ("TOOLS", wrench),
    ("LOCK", lambda p: (p.arc(18, 14, 7.5, 180, 0, 3), p.line((12, 14), (12, 18)), p.line((24, 14), (24, 18)), p.fill(7, 16, 29, 31, 3))),
    ("FLASH", lambda p: (p.line((18, 5), (18, 20), w=4), p.poly((10, 17), (26, 17), (18, 26)), p.line((6, 24), (6, 31), (30, 31), (30, 24)))),
    ("LIST", lambda p: [(p.dot(7, y, 2.2), p.line((13, y), (30, y))) for y in (9, 18, 27)]),
    ("TORCH", lambda p: (p.ring(18, 18, 6.5), [p.line((18 + 10.5 * math.cos(a), 18 + 10.5 * math.sin(a)), (18 + 14.5 * math.cos(a), 18 + 14.5 * math.sin(a))) for a in [i * math.pi / 4 for i in range(8)]])),
    ("WATCH", lambda p: (p.ring(18, 20, 12), p.line((18, 20), (18, 13)), p.line((14, 4), (22, 4)))),
    ("TIMER", lambda p: (p.line((9, 4), (27, 4)), p.line((9, 32), (27, 32)), p.line((11, 5), (11, 10), (25, 26), (25, 31), w=2), p.line((25, 5), (25, 10), (11, 26), (11, 31), w=2), p.poly((12, 31), (24, 31), (18, 24)))),
    ("SNAKE", snake),
    ("TEST", lambda p: (p.line((7, 19), (14, 27), (29, 9), w=4))),
    ("CUT", lambda p: (p.line((9, 9), (27, 27), w=4), p.line((27, 9), (9, 27), w=4))),
    ("SCREEN", lambda p: (p.dot(18, 18, 13), p.poly((18, 5), (18, 31), (31, 31), (31, 5), f=0), p.arc(18, 18, 13.5, 270, 90, 2))),
    ("BELL", lambda p: (p.arc(18, 15, 8, 180, 0, 4), p.fill(10, 15, 26, 25, 0), p.poly((10, 20), (26, 20), (30, 27), (6, 27)), p.dot(18, 30, 2.8))),
    ("BATTERY", lambda p: (p.box(4, 10, 29, 26), p.fill(30, 15, 33, 21), p.fill(8, 14, 19, 22))),
]

print("/* Generated by tools/gen_fonts.py. Inter: SIL Open Font License 1.1. DejaVu Sans Mono: Bitstream Vera license. Do not edit. */")
print("#pragma once\n#include <stdint.h>")
print("typedef struct { uint16_t cp; uint8_t w, h; int8_t dx, dy; uint8_t adv; uint32_t off; } glyph_t;")
print("typedef struct { const glyph_t *g; const uint8_t *bits; uint16_t n; uint8_t height; } font_t;")

def array(name, v):
    print(f"static const uint8_t {name}[] = {{")
    for i in range(0, len(v), 32): print(" " + "".join(f"{b}," for b in v[i:i + 32]))
    print("};")

def pack(im):
    """rows of 4-bit pixels, each row starting on a byte"""
    w, h = im.size; px = [min(15, (v + 8) // 17) for v in im.tobytes()]; out = []
    for r in range(h):
        row = px[r * w:(r + 1) * w] + [0]; out += [(row[i] << 4) | row[i + 1] for i in range(0, w, 2)]
    return out

for name, file, size, cps in FONTS:
    f = ImageFont.truetype(file, size); asc, desc = f.getmetrics(); bits, glyphs = [], []
    for cp in cps:
        x0, y0, x1, y1 = f.getbbox(chr(cp)); adv = round(f.getlength(chr(cp))); w, h = max(0, x1 - x0), max(0, y1 - y0); off = len(bits)
        if w and h:
            im = Image.new("L", (w, h), 0); ImageDraw.Draw(im).text((-x0, -y0), chr(cp), font=f, fill=255); bits += pack(im)
        glyphs.append((cp, w, h, x0, y0, adv, off))
    array(f"{name}_bits", bits)
    print(f"static const glyph_t {name}_glyphs[] = {{")
    for g in glyphs: print("  {%d,%d,%d,%d,%d,%d,%d}," % g)
    print("};")
    print(f"static const font_t font_{name} = {{ {name}_glyphs, {name}_bits, {len(glyphs)}, {asc + desc} }};")

f = ImageFont.truetype(mono, MONO_SIZE); asc, desc = f.getmetrics(); bits = []
for cp in LATIN:
    im = Image.new("L", (MONO_W, MONO_H), 0); ImageDraw.Draw(im).text((0, (MONO_H - asc - desc) // 2), chr(cp), font=f, fill=255); bits += pack(im)
print(f"/* fixed cells of {MONO_W} x {MONO_H}: 0x20 to 0x7E, then 0xA0 to 0xFF */\n#define MONO_W {MONO_W}\n#define MONO_H {MONO_H}")
array("mono_bits", bits)
print(f"#define ICON_SIZE {N}")
array("icon_bits", [b for _, fn in ICONS for b in pack(icon(fn))])
sys.stderr.write("icons: " + ", ".join("IC_" + n for n, _ in ICONS) + "\n")
if len(sys.argv) > 3:                               # contact sheet, to look at the icons
    sheet = Image.new("L", (N * len(ICONS), N)); [sheet.paste(icon(fn), (i * N, 0)) for i, (_, fn) in enumerate(ICONS)]; sheet.save(sys.argv[3])
