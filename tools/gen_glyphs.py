#!/usr/bin/env python3
"""Builds the handwriting recognizer's built-in letter shapes.

Each character gets one or more "variants": the common ways people write it.
Stroke order and direction don't matter to the recognizer ($P point clouds),
so a variant only needs the right shape and proportions.

Units: x-height = 1. y grows downward: baseline y = 0, top of 'x' y = -1,
capitals/ascenders y = -1.45, descenders down to y = +0.5.

Writes source/hw/GlyphData.inc, and with --sheet a proof image of every variant.
"""
import math, os, sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
CAP = 1.45

def arc(cx, cy, rx, ry, a0, a1, step=10):
    n = max(2, int(abs(a1 - a0) / step) + 1)
    return [(cx + rx * math.cos(math.radians(a0 + (a1 - a0) * i / (n - 1))),
             cy + ry * math.sin(math.radians(a0 + (a1 - a0) * i / (n - 1)))) for i in range(n)]

def ln(*pts):
    out = [pts[0]]
    for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
        k = max(1, int(math.hypot(x1 - x0, y1 - y0) / 0.08))
        out += [(x0 + (x1 - x0) * i / k, y0 + (y1 - y0) * i / k) for i in range(1, k + 1)]
    return out

def sp(*pts):
    """Catmull-Rom spline through the points."""
    p = [pts[0]] + list(pts) + [pts[-1]]
    out = [pts[0]]
    for i in range(1, len(p) - 2):
        p0, p1, p2, p3 = p[i - 1], p[i], p[i + 1], p[i + 2]
        for k in range(1, 9):
            t = k / 8
            out.append(tuple(0.5 * (2 * p1[j] + (-p0[j] + p2[j]) * t + (2 * p0[j] - 5 * p1[j] + 4 * p2[j] - p3[j]) * t * t
                                    + (-p0[j] + 3 * p1[j] - 3 * p2[j] + p3[j]) * t ** 3) for j in range(2)))
    return out

def dot(x, y):
    return [(x, y), (x + 0.02, y + 0.02)]

def cat(*parts):
    out = []
    for p in parts: out += p if not out or p[0] != out[-1] else p[1:]
    return out

def scale(strokes, sx, sy=None):
    sy = sx if sy is None else sy
    return [[(x * sx, y * sy) for x, y in s] for s in strokes]

GLYPHS = []
def G(ch, *strokes):
    GLYPHS.append((ch, [list(s) for s in strokes]))

BOWL = arc(.4, -.5, .4, .5, -10, -350)          # the round part of a, d, g, q
BOWL_R = arc(.4, -.5, .4, .5, 180, -180)       # round part of b, p (touches the stem on the left)

# ---------------------------------------------------------------- lowercase
G('a', BOWL, ln((.8, -1), (.8, 0)))
G('a', sp((.12, -.85), (.42, -1), (.75, -.85), (.78, -.4), (.8, 0)), arc(.42, -.28, .36, .28, -10, -350))
G('b', ln((0, -CAP), (0, 0)), BOWL_R)
G('c', arc(.42, -.5, .42, .5, -45, -315))
G('d', BOWL, ln((.8, -CAP), (.8, 0)))
G('e', cat(ln((.05, -.5), (.85, -.5)), arc(.45, -.5, .42, .5, 0, -315)))
G('f', sp((.8, -1.3), (.55, -CAP), (.35, -1.3), (.3, -1), (.3, 0)), ln((0, -1), (.65, -1)))
G('g', BOWL, sp((.8, -1), (.8, 0), (.75, .35), (.45, .5), (.1, .4)))
G('h', ln((0, -CAP), (0, 0)), sp((0, -.55), (.25, -.95), (.6, -.95), (.8, -.6), (.8, 0)))
G('i', ln((0, -1), (0, 0)), dot(0, -1.35))
G('j', sp((.45, -1), (.45, .3), (.3, .5), (.05, .4)), dot(.45, -1.35))
G('k', ln((0, -CAP), (0, 0)), ln((.7, -1), (.03, -.45), (.75, 0)))
G('k', ln((0, -CAP), (0, 0)), sp((0, -.4), (.5, -.95), (.65, -.75), (.1, -.5), (.7, 0)))
G('l', ln((0, -CAP), (0, 0)))
G('l', sp((0, -CAP), (0, -.15), (.15, 0), (.3, -.05)))
G('m', ln((0, -1), (0, 0)), sp((0, -.65), (.15, -.95), (.38, -.95), (.5, -.65), (.5, 0)),
       sp((.5, -.65), (.65, -.95), (.88, -.95), (1, -.65), (1, 0)))
G('n', ln((0, -1), (0, 0)), sp((0, -.6), (.25, -.95), (.6, -.95), (.8, -.6), (.8, 0)))
G('o', arc(.42, -.5, .42, .5, -90, -450))
G('p', ln((0, -1), (0, .5)), BOWL_R)
G('q', BOWL, ln((.8, -1), (.8, .5)))
G('q', BOWL, sp((.8, -1), (.8, .45), (1, .3)))
G('r', ln((0, -1), (0, 0)), sp((0, -.55), (.2, -.9), (.45, -1), (.7, -.92)))
G('s', sp((.7, -.88), (.45, -1), (.15, -.9), (.15, -.65), (.4, -.5), (.65, -.35), (.65, -.1), (.4, 0), (.08, -.1)))
G('t', sp((.3, -1.3), (.3, -.15), (.45, 0), (.65, -.05)), ln((0, -.95), (.65, -.95)))
G('t', ln((.3, -1.3), (.3, 0)), ln((0, -.95), (.62, -.95)))
G('u', sp((0, -1), (0, -.35), (.15, -.03), (.4, 0), (.65, -.03), (.8, -.35), (.8, -1)), ln((.8, -1), (.8, 0)))
G('u', sp((0, -1), (0, -.35), (.15, -.03), (.4, 0), (.65, -.03), (.8, -.35), (.8, -1)))
G('v', ln((0, -1), (.4, 0), (.8, -1)))
G('w', ln((0, -1), (.25, 0), (.5, -.75), (.75, 0), (1, -1)))
G('x', ln((0, -1), (.8, 0)), ln((.8, -1), (0, 0)))
G('y', ln((0, -1), (.42, -.05)), ln((.8, -1), (.15, .5)))
G('y', sp((0, -1), (0, -.4), (.15, -.05), (.4, 0), (.65, -.05), (.8, -.4)), sp((.8, -1), (.8, .3), (.6, .5), (.3, .5), (.1, .35)))
G('z', ln((0, -1), (.8, -1), (0, 0), (.8, 0)))

# ---------------------------------------------------------------- uppercase
G('A', ln((0, 0), (.5, -CAP), (1, 0)), ln((.22, -.55), (.78, -.55)))
G('B', ln((0, -CAP), (0, 0)), sp((0, -CAP), (.5, -1.42), (.68, -1.1), (.5, -.78), (0, -.75)),
       sp((0, -.75), (.6, -.72), (.78, -.38), (.6, -.03), (0, 0)))
G('C', arc(.6, -.725, .6, .725, -45, -315))
G('D', ln((0, -CAP), (0, 0)), sp((0, -CAP), (.55, -1.35), (.85, -.725), (.55, -.1), (0, 0)))
G('E', ln((.8, -CAP), (0, -CAP), (0, 0), (.8, 0)), ln((0, -.725), (.65, -.725)))
G('F', ln((.8, -CAP), (0, -CAP), (0, 0)), ln((0, -.75), (.6, -.75)))
G('G', cat(arc(.6, -.725, .6, .725, -40, -340), ln((1.16, -.5), (1.16, -.62), (.7, -.62))))
G('H', ln((0, -CAP), (0, 0)), ln((.9, -CAP), (.9, 0)), ln((0, -.725), (.9, -.725)))
G('I', ln((.3, -CAP), (.3, 0)), ln((0, -CAP), (.6, -CAP)), ln((0, 0), (.6, 0)))
G('I', ln((0, -CAP), (0, 0)))
G('J', sp((.8, -CAP), (.8, -.3), (.6, 0), (.3, 0), (.05, -.3)))
G('J', ln((.4, -CAP), (1.1, -CAP)), sp((.8, -CAP), (.8, -.3), (.6, 0), (.3, 0), (.05, -.3)))
G('K', ln((0, -CAP), (0, 0)), ln((.85, -CAP), (.03, -.7), (.9, 0)))
G('L', ln((0, -CAP), (0, 0), (.8, 0)))
G('M', ln((0, 0), (0, -CAP), (.55, -.5), (1.1, -CAP), (1.1, 0)))
G('M', ln((0, 0), (.15, -CAP), (.55, -.4), (.95, -CAP), (1.1, 0)))
G('N', ln((0, 0), (0, -CAP), (.9, 0), (.9, -CAP)))
G('O', arc(.6, -.725, .6, .725, -90, -450))
G('P', ln((0, -CAP), (0, 0)), sp((0, -CAP), (.55, -1.4), (.75, -1.1), (.55, -.75), (0, -.72)))
G('Q', arc(.6, -.725, .6, .725, -90, -450), ln((.7, -.35), (1.25, .08)))
G('R', ln((0, -CAP), (0, 0)), sp((0, -CAP), (.55, -1.4), (.75, -1.1), (.55, -.75), (0, -.72)), ln((.3, -.72), (.85, 0)))
G('S', *scale([sp((.7, -.88), (.45, -1), (.15, -.9), (.15, -.65), (.4, -.5), (.65, -.35), (.65, -.1), (.4, 0), (.08, -.1))], 1.25, CAP))
G('T', ln((0, -CAP), (1, -CAP)), ln((.5, -CAP), (.5, 0)))
G('U', sp((0, -CAP), (0, -.4), (.2, -.03), (.5, 0), (.8, -.03), (1, -.4), (1, -CAP)))
G('V', ln((0, -CAP), (.55, 0), (1.1, -CAP)))
G('W', ln((0, -CAP), (.33, 0), (.66, -1), (1, 0), (1.33, -CAP)))
G('X', ln((0, -CAP), (1, 0)), ln((1, -CAP), (0, 0)))
G('Y', ln((0, -CAP), (.5, -.7)), ln((1, -CAP), (.5, -.7), (.5, 0)))
G('Z', ln((0, -CAP), (1, -CAP), (0, 0), (1, 0)))

# ---------------------------------------------------------------- digits
G('0', arc(.45, -.725, .45, .725, -90, -450))
G('1', ln((.4, -CAP), (.4, 0)))
G('1', ln((.1, -1.15), (.4, -CAP), (.4, 0)))
G('1', ln((.1, -1.15), (.4, -CAP), (.4, 0)), ln((.1, 0), (.7, 0)))
G('2', cat(sp((.05, -1.15), (.3, -1.42), (.65, -1.4), (.8, -1.1), (.6, -.7), (0, 0)), ln((0, 0), (.85, 0))))
G('3', sp((.05, -1.3), (.4, -CAP), (.75, -1.3), (.7, -.95), (.35, -.78), (.75, -.6), (.82, -.25), (.45, 0), (.05, -.12)))
G('4', ln((.65, 0), (.65, -CAP), (0, -.45), (.9, -.45)))
G('4', ln((.1, -CAP), (0, -.45), (.85, -.45)), ln((.65, -1), (.65, 0)))
G('5', cat(ln((.75, -CAP), (.12, -CAP), (.07, -.8)), sp((.07, -.8), (.45, -.92), (.78, -.65), (.78, -.25), (.45, 0), (.05, -.12))))
G('6', sp((.7, -1.4), (.35, -1.2), (.05, -.6), (.1, -.12), (.45, 0), (.75, -.2), (.75, -.55), (.45, -.75), (.08, -.55)))
G('7', ln((0, -CAP), (.85, -CAP), (.3, 0)))
G('7', ln((0, -CAP), (.85, -CAP), (.3, 0)), ln((.3, -.72), (.75, -.72)))
G('8', sp((.75, -1.2), (.45, -CAP), (.12, -1.2), (.4, -.8), (.78, -.4), (.45, 0), (.1, -.35), (.45, -.78), (.75, -1.2)))
G('8', arc(.42, -1.1, .3, .35, -90, -450), arc(.42, -.38, .4, .38, -90, -450))
G('9', arc(.42, -1.05, .38, .4, 0, -360), ln((.8, -1.05), (.75, 0)))
G('9', arc(.42, -1.05, .38, .4, 0, -360), sp((.8, -1.05), (.75, -.4), (.5, 0), (.2, -.05)))

# ---------------------------------------------------------------- punctuation
# (Dots, commas and apostrophes are recognized by size and position instead.)
G('!', ln((.1, -CAP), (.1, -.4)), dot(.1, -.03))
G('?', sp((0, -1.15), (.25, -CAP), (.6, -1.35), (.62, -1), (.3, -.7), (.3, -.35)), dot(.3, -.03))
G('-', ln((0, -.5), (.6, -.5)))
G('(', arc(.55, -.5, .45, .95, -120, -240))
G(')', arc(0, -.5, .45, .95, -60, 60))
G('/', ln((0, .2), (.7, -CAP)))
G('+', ln((0, -.55), (.7, -.55)), ln((.35, -.9), (.35, -.2)))
G('=', ln((0, -.7), (.7, -.7)), ln((0, -.35), (.7, -.35)))
G('@', arc(.55, -.6, .25, .3, 0, -360), sp((.8, -.9), (.8, -.4), (1, -.35), (1.1, -.7), (.9, -1.15), (.5, -1.25),
                                          (.1, -.95), (0, -.5), (.25, -.05), (.6, 0), (.9, -.1)))
G('&', sp((.9, 0), (.25, -.85), (.3, -1.35), (.55, -1.35), (.55, -1.05), (.1, -.55), (.1, -.15), (.4, 0), (.85, -.55)))

def write_inc():
    labels = []
    data = []
    for ch, strokes in GLYPHS:
        if ch not in labels: labels.append(ch)
        data += [labels.index(ch), len(strokes)]
        for s in strokes:
            data.append(len(s))
            for x, y in s: data += [round(x * 1000), round(y * 1000)]
    data.append(-1)
    esc = lambda c: c.replace("\\", "\\\\").replace('"', '\\"')
    with open(os.path.join(ROOT, "source", "hw", "GlyphData.inc"), "w") as f:
        f.write("// Generated by tools/gen_glyphs.py: do not edit by hand.\n")
        f.write("// Layout: label index, stroke count, then per stroke: point count, x, y... (units x1000); -1 ends.\n")
        f.write("static const char* const kGlyphLabels[] = {%s};\n" % ", ".join('"%s"' % esc(c) for c in labels))
        f.write("static const int16_t kGlyphData[] = {\n")
        for i in range(0, len(data), 16):
            f.write("    " + ", ".join(str(v) for v in data[i:i + 16]) + ",\n")
        f.write("};\n")
    print("%d variants of %d characters, %d values" % (len(GLYPHS), len(labels), len(data)))

def sheet(path):
    from PIL import Image, ImageDraw
    cell, cols = 90, 12
    rows = (len(GLYPHS) + cols - 1) // cols
    img = Image.new("RGB", (cols * cell, rows * cell), "white")
    d = ImageDraw.Draw(img)
    for i, (ch, strokes) in enumerate(GLYPHS):
        ox, oy = (i % cols) * cell, (i // cols) * cell
        u = 34
        bx, by = ox + 20, oy + 62
        d.rectangle([ox, oy, ox + cell - 1, oy + cell - 1], outline=(220, 220, 220))
        d.line([ox + 4, by, ox + cell - 4, by], fill=(150, 190, 230))
        d.line([ox + 4, by - u, ox + cell - 4, by - u], fill=(220, 230, 240))
        for s in strokes:
            pts = [(bx + x * u, by + y * u) for x, y in s]
            if len(pts) > 1: d.line(pts, fill=(30, 40, 60), width=3)
            d.ellipse([pts[0][0] - 2, pts[0][1] - 2, pts[0][0] + 2, pts[0][1] + 2], fill=(220, 60, 60))
        d.text((ox + 4, oy + 3), ch, fill=(200, 0, 0))
    img.save(path)

if __name__ == "__main__":
    write_inc()
    if "--sheet" in sys.argv: sheet(sys.argv[sys.argv.index("--sheet") + 1])
