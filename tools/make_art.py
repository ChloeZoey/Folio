#!/usr/bin/env python3
"""Generates PocketOS's home-menu artwork (needs Pillow):
  icon.png          48x48 app icon (used for the .3dsx and the .cia)
  meta/banner.png   256x128 home-menu banner (for the .cia)
  meta/banner.wav   short chime played with the banner (for the .cia)
Both pictures show the PocketOS logo (a little PDA and stylus on a cyan tile)
ringed by the nine app tiles, drawn like the launcher's (source/ui/Icons.cpp
drawIcon / drawAppTile, colours from source/apps/AppRegistry.cpp).
Run from anywhere: tools/make_art.py [preview-dir]
With a preview directory it also writes 4x-enlarged previews there."""
import math, os, struct, sys, wave
from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
FONTS = ["/usr/share/fonts/google-noto/NotoSans-ExtraBold.ttf",
         "/usr/share/fonts/google-noto/NotoSans-Bold.ttf",
         "/usr/share/fonts/dejavu-sans-fonts/DejaVuSans-Bold.ttf"]
FONTS_MED = ["/usr/share/fonts/google-noto/NotoSans-SemiBold.ttf",
             "/usr/share/fonts/dejavu-sans-fonts/DejaVuSans-Bold.ttf"]
LOGO_TOP, LOGO_BOTTOM = (0x2A, 0xC4, 0xE6), (0x07, 0x7A, 0xA3)
INK = (0x24, 0x30, 0x3C)
SS = 8   # supersampling factor: everything is drawn 8x and box-filtered down

def rgb(h): return ((h >> 16) & 255, (h >> 8) & 255, h & 255)

# The launcher's apps in launcher order, with their tile gradients.
APPS = [("clock", 0x5AB0F5, 0x2B72D2), ("timer", 0xFFB259, 0xF0761C),
        ("stopwatch", 0x63D98F, 0x23A257), ("calculator", 0x7E8DA3, 0x46536A),
        ("contacts", 0xBB95F4, 0x7D4ED3), ("notes", 0xFFD95C, 0xEFA712),
        ("calendar", 0xFF8282, 0xDB4343), ("todo", 0x48DCCD, 0x12A194),
        ("settings", 0xB9C4CF, 0x7F8C99)]

def font(paths, size):
    for p in paths:
        if os.path.exists(p): return ImageFont.truetype(p, size)
    return ImageFont.load_default()

def font_file(paths):
    for p in paths:
        if os.path.exists(p): return p
    return None

# --- glyphs ------------------------------------------------------------------

class Glyph:
    """Paints drawIcon's 32x32 design grid into an alpha mask (255 = white glyph,
    0 = the tile showing through; drawIcon's 'bg' cut-outs paint 0, faded parts
    paint their alpha). x0, y0 is the grid's top-left, u the pixels per unit."""
    def __init__(self, mask, x0, y0, u):
        self.d, self.x0, self.y0, self.u = ImageDraw.Draw(mask), x0, y0, u
    def P(self, x, y): return (self.x0 + x * self.u, self.y0 + y * self.u)
    def rect(self, x, y, w, h, a=255):
        p0, p1 = self.P(x, y), self.P(x + w, y + h)
        self.d.rectangle([p0[0], p0[1], p1[0] - 1, p1[1] - 1], fill=a)
    def rrect(self, x, y, w, h, r, a=255):
        p0, p1 = self.P(x, y), self.P(x + w, y + h)
        self.d.rounded_rectangle([p0[0], p0[1], p1[0] - 1, p1[1] - 1], radius=r * self.u, fill=a)
    def circle(self, cx, cy, r, a=255):
        (x, y), rr = self.P(cx, cy), r * self.u
        self.d.ellipse([x - rr, y - rr, x + rr, y + rr], fill=a)
    def ring(self, cx, cy, ri, ro, a=255):
        self.circle(cx, cy, ro, a); self.circle(cx, cy, ri, 0)
    def tri(self, *pts, a=255):
        self.d.polygon([self.P(pts[i], pts[i + 1]) for i in range(0, 6, 2)], fill=a)
    def pie(self, cx, cy, r, a0, a1, a=255):
        (x, y), rr = self.P(cx, cy), r * self.u
        self.d.pieslice([x - rr, y - rr, x + rr, y + rr], math.degrees(a0), math.degrees(a1), fill=a)
    def line(self, x0, y0, x1, y1, t, a=255):
        """Like C2D_DrawLine: a quad of thickness t, no caps."""
        dx, dy = x1 - x0, y1 - y0
        n = math.hypot(dx, dy) or 1
        nx, ny = -dy / n * t / 2, dx / n * t / 2
        self.d.polygon([self.P(x0 + nx, y0 + ny), self.P(x1 + nx, y1 + ny),
                        self.P(x1 - nx, y1 - ny), self.P(x0 - nx, y0 - ny)], fill=a)

def draw_glyph(g, name):
    """A port of drawIcon (source/ui/Icons.cpp)."""
    if name == "clock":
        g.ring(16, 16, 9, 11.5)
        g.rect(15, 9, 2, 8); g.rect(15, 15, 7, 2)
    elif name == "timer":
        g.rect(7, 4, 18, 3); g.rect(7, 25, 18, 3)
        g.tri(8.5, 7, 23.5, 7, 16, 16, a=115)
        g.tri(12.5, 11, 19.5, 11, 16, 16)
        g.tri(8.5, 25, 23.5, 25, 16, 16)
    elif name == "stopwatch":
        g.rect(14, 2, 4, 4)
        g.line(24, 9, 26.5, 6.5, 3)
        g.ring(16, 18, 8.5, 11.5)
        g.line(16, 18, 20, 13, 2.2)
        g.circle(16, 18, 1.8)
    elif name == "calculator":
        g.rrect(6, 2, 20, 28, 2.5)
        g.rect(9, 5, 14, 5, 0)
        for row in range(3):
            for col in range(3): g.rect(9 + col * 5, 13 + row * 5, 4, 4, 0)
    elif name == "contacts":
        g.circle(16, 10, 5.5)
        g.pie(16, 28, 10, math.pi, 2 * math.pi)
    elif name == "notes":
        g.rrect(7, 3, 18, 26, 2)
        for i in range(4): g.rect(10, 8 + i * 5, 7 if i == 3 else 12, 2, 0)
    elif name == "calendar":
        g.rrect(5, 6, 22, 22, 2.5)
        g.rect(5, 10, 22, 2, 0)
        g.rect(9, 3, 3, 6); g.rect(20, 3, 3, 6)
        for row in range(2):
            for col in range(3): g.rect(8 + col * 6, 15 + row * 6, 4, 4, 0)
    elif name == "todo":
        for i in range(3):
            y = 6 + i * 8
            if i == 0:
                g.rect(4, y, 6, 6)
                g.line(5.2, y + 3, 6.6, y + 4.6, 1.4, 0)
                g.line(6.6, y + 4.6, 8.9, y + 1.3, 1.4, 0)
                g.rect(13, y + 2, 11, 2, 140)
            else:
                g.rect(4, y, 6, 1); g.rect(4, y + 5, 6, 1)
                g.rect(4, y, 1, 6); g.rect(9, y, 1, 6)
                g.rect(13, y + 2, 15, 2)
    elif name == "settings":
        for i in range(4):
            a = i * math.pi / 4
            dx, dy = math.cos(a) * 11.5, math.sin(a) * 11.5
            g.line(16 - dx, 16 - dy, 16 + dx, 16 + dy, 4)
        g.circle(16, 16, 8.5)
        g.circle(16, 16, 3.5, 0)

def draw_glyph_small(g, name):
    """Bolder, simpler versions of the glyphs for the 48x48 icon's 10 px tiles.
    The glyph box there is 8 px, so 4 design units are one pixel: edges sit on
    multiples of 4 where they can, to stay crisp."""
    if name == "clock":
        g.ring(16, 16, 11, 16)
        g.rect(12, 5, 4, 11); g.rect(12, 12, 11, 4)
    elif name == "timer":
        g.rect(4, 0, 24, 4); g.rect(4, 28, 24, 4)
        g.tri(6, 4, 26, 4, 16, 16, a=110)
        g.tri(6, 28, 26, 28, 16, 16)
    elif name == "stopwatch":
        g.rect(12, 0, 8, 4)
        g.ring(16, 19, 8, 13)
        g.line(16, 19, 21, 13, 4)
    elif name == "calculator":
        g.rrect(4, 0, 24, 32, 4)
        g.rect(8, 4, 16, 8, 0)
        for y in (16, 24):
            for x in (8, 20): g.rect(x, y, 4, 4, 0)
    elif name == "contacts":
        g.circle(16, 9, 7.5)
        g.pie(16, 32, 14, math.pi, 2 * math.pi)
    elif name == "notes":
        g.rrect(4, 0, 24, 32, 4)
        g.rect(8, 8, 16, 4, 0); g.rect(8, 16, 16, 4, 0); g.rect(8, 24, 8, 4, 0)
    elif name == "calendar":
        g.rrect(4, 4, 24, 28, 4)
        g.rect(4, 12, 24, 4, 0)
        g.rect(8, 0, 4, 8); g.rect(20, 0, 4, 8)
        g.rect(8, 20, 16, 8, 0); g.rect(16, 20, 4, 4)   # a page with today marked
    elif name == "todo":
        g.rect(0, 4, 12, 12); g.rect(16, 8, 16, 4, 150)
        g.rect(0, 20, 12, 12); g.rect(4, 24, 4, 4, 0); g.rect(16, 24, 16, 4)
    elif name == "settings":
        for i in range(4):
            a = i * math.pi / 4
            dx, dy = math.cos(a) * 15, math.sin(a) * 15
            g.line(16 - dx, 16 - dy, 16 + dx, 16 + dy, 7)
        g.circle(16, 16, 10.5)
        g.circle(16, 16, 4.5, 0)

# --- tiles -------------------------------------------------------------------

def vgrad(w, h, a, b, y0=0, y1=None):
    """w x h RGBA image, colour a at row y0 fading to b at row y1."""
    y1 = h if y1 is None else y1
    col = Image.new("RGBA", (1, h))
    for y in range(h):
        t = min(1, max(0, (y - y0) / max(1, y1 - y0)))
        col.putpixel((0, y), tuple(int(a[i] + (b[i] - a[i]) * t + .5) for i in range(3)) + (255,))
    return col.resize((w, h), Image.NEAREST)

def squircle(size, radius):
    m = Image.new("L", (size, size), 0)
    ImageDraw.Draw(m).rounded_rectangle([0, 0, size - 1, size - 1], radius=radius, fill=255)
    return m

def app_tile(size, top, bottom, glyph=None, small=False, gloss=0x66):
    """drawAppTile at `size` px (already supersampled), without its shadow:
    rounded square, vertical gradient, gloss on the top half, white glyph."""
    r = size * 0.24
    shape = squircle(size, r)
    img = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    img.paste(vgrad(size, size, top, bottom), (0, 0), shape)
    # gloss: white 0x66 at the top fading to 0x08 halfway down, inset 2/42 of the tile
    inset = size * 2 / 42
    gh = int(size * 0.48)
    gm = Image.new("L", (size, size), 0)
    ImageDraw.Draw(gm).rounded_rectangle([inset, inset, size - 1 - inset, inset + gh], radius=max(1, r - inset), fill=255)
    ramp = Image.new("L", (1, size), 0)
    for y in range(size):
        t = (y - inset) / max(1, gh)
        ramp.putpixel((0, y), int(gloss + (0x08 - gloss) * t) if 0 <= t <= 1 else 0)
    ga = Image.composite(ramp.resize((size, size)), Image.new("L", (size, size), 0), gm)
    white = Image.new("RGBA", (size, size), (255, 255, 255, 255))
    white.putalpha(ga)
    img = Image.alpha_composite(img, white)
    if glyph:
        mask = Image.new("L", (size, size), 0)
        gs = size * (0.8 if small else 0.76)   # glyph box; drawAppTile's is 0.76
        g = Glyph(mask, (size - gs) / 2, (size - gs) / 2, gs / 32)
        (draw_glyph_small if small else draw_glyph)(g, glyph)
        fg = Image.new("RGBA", (size, size), (255, 255, 255, 255))
        fg.putalpha(mask)
        img = Image.alpha_composite(img, fg)
    return img

def logo_tile(size):
    """The PocketOS logo: glossy cyan tile with a little PDA and stylus."""
    s = size
    img = app_tile(s, LOGO_TOP, LOGO_BOTTOM, gloss=0x50)
    d = ImageDraw.Draw(img)
    x0, y0, x1, y1 = s * .27, s * .15, s * .70, s * .85
    d.rounded_rectangle([x0, y0 + s * .03, x1, y1 + s * .03], radius=s * .07, fill=(0, 40, 60, 90))
    d.rounded_rectangle([x0, y0, x1, y1], radius=s * .07, fill=(255, 255, 255, 255))
    d.rounded_rectangle([x0 + s * .05, y0 + s * .06, x1 - s * .05, y0 + s * .43], radius=s * .03, fill=(0xD8, 0xF2, 0xF9, 255))
    for i, w in enumerate([.26, .18, .22]):
        yy = y0 + s * (.13 + i * .09)
        d.rounded_rectangle([x0 + s * .09, yy, x0 + s * (.09 + w), yy + s * .035], radius=s * .017, fill=(0x0A, 0x87, 0xAE, 255))
    for i in range(3):
        cx = x0 + s * (.10 + i * .115)
        d.ellipse([cx, y1 - s * .2, cx + s * .07, y1 - s * .13], fill=(0x0A, 0x87, 0xAE, 255))
    d.line([s * .62, s * .9, s * .86, s * .38], fill=(0xFF, 0xC4, 0x3D, 255), width=int(s * .07))
    d.line([s * .62, s * .9, s * .655, s * .825], fill=(0x24, 0x30, 0x3C, 255), width=int(s * .07))
    return img

def logo_small(size):
    """The logo simplified for the 48x48 icon: chunkier PDA, fewer parts."""
    s = size
    img = app_tile(s, LOGO_TOP, LOGO_BOTTOM, gloss=0x50)
    d = ImageDraw.Draw(img)
    x0, y0, x1, y1 = s * .25, s * .15, s * .69, s * .85
    d.rounded_rectangle([x0, y0 + s * .04, x1, y1 + s * .04], radius=s * .08, fill=(0, 40, 60, 90))
    d.rounded_rectangle([x0, y0, x1, y1], radius=s * .08, fill=(255, 255, 255, 255))
    d.rounded_rectangle([x0 + s * .06, y0 + s * .07, x1 - s * .06, y0 + s * .42], radius=s * .03, fill=(0xC4, 0xEC, 0xF7, 255))
    for i, w in enumerate([.24, .16]):
        yy = y0 + s * (.14 + i * .12)
        d.rectangle([x0 + s * .10, yy, x0 + s * (.10 + w), yy + s * .06], fill=(0x0A, 0x87, 0xAE, 255))
    for i in range(2):
        cx = x0 + s * (.11 + i * .14)
        d.ellipse([cx, y1 - s * .21, cx + s * .09, y1 - s * .12], fill=(0x0A, 0x87, 0xAE, 255))
    d.line([s * .63, s * .9, s * .87, s * .40], fill=(0xFF, 0xC4, 0x3D, 255), width=int(s * .10))
    d.line([s * .63, s * .9, s * .665, s * .825], fill=(0x24, 0x30, 0x3C, 255), width=int(s * .10))
    return img

def shadow_of(img, offset, blur, color, alpha):
    """A soft drop shadow for img (same size canvas)."""
    sh = Image.new("RGBA", img.size, color + (0,))
    a = img.split()[3].point(lambda v: v * alpha // 255)
    sh.putalpha(a)
    sh = sh.transform(sh.size, Image.AFFINE, (1, 0, -offset[0], 0, 1, -offset[1]))
    return sh.filter(ImageFilter.GaussianBlur(blur)) if blur else sh

def place(layer, tile, cx, cy):
    layer.alpha_composite(tile, (int(round(cx - tile.width / 2)), int(round(cy - tile.height / 2))))

def ring_art(size, ring_r, tile_px, logo_px, small, shadow, orbit):
    """Transparent size x size picture (in final px, drawn SS x): the logo in
    the middle, the nine app tiles on a circle of radius ring_r around it,
    Clock at the top and the rest clockwise in launcher order."""
    S = size * SS
    c = S / 2
    tiles = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    if orbit:   # a faint track the tiles sit on
        w, a = orbit
        ImageDraw.Draw(tiles).ellipse([c - ring_r * SS, c - ring_r * SS, c + ring_r * SS, c + ring_r * SS],
                                      outline=(255, 255, 255, a), width=int(w * SS))
    for i, (name, top, bottom) in enumerate(APPS):
        ang = -math.pi / 2 + 2 * math.pi * i / len(APPS)
        t = app_tile(int(tile_px * SS), rgb(top), rgb(bottom), name, small)
        # snap each tile to whole pixels so its edges stay crisp
        x = round(size / 2 + math.cos(ang) * ring_r - tile_px / 2)
        y = round(size / 2 + math.sin(ang) * ring_r - tile_px / 2)
        tiles.alpha_composite(t, (x * SS, y * SS))
    logo = (logo_small if small else logo_tile)(int(logo_px * SS))
    place(tiles, logo, c, c)
    out = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    if shadow:
        dy, blur, alpha = shadow
        out = Image.alpha_composite(out, shadow_of(tiles, (0, dy * SS), blur * SS, (0x0E, 0x22, 0x33), alpha))
    out = Image.alpha_composite(out, tiles)
    return out.resize((size, size), Image.BOX)

def icon():
    img = ring_art(48, 18, 10, 18, small=True, shadow=(0.6, 0.5, 110), orbit=None)
    img.save(os.path.join(ROOT, "icon.png"))
    return img

def banner():
    w, h = 256, 128
    bg = vgrad(w, h, (0xF7, 0xFA, 0xFD), (0xC8, 0xD8, 0xE6))
    grid = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    gd = ImageDraw.Draw(grid)
    for x in range(0, w, 16): gd.line([x, 0, x, h], fill=(0x4F, 0x73, 0x92, 22))
    for y in range(0, h, 16): gd.line([0, y, w, y], fill=(0x4F, 0x73, 0x92, 22))
    bg = Image.alpha_composite(bg, grid)
    # a soft white glow behind the ring
    glow = Image.new("RGBA", (w, h), (255, 255, 255, 0))
    ImageDraw.Draw(glow).ellipse([14, 8, 126, 120], fill=(255, 255, 255, 170))
    bg = Image.alpha_composite(bg, glow.filter(ImageFilter.GaussianBlur(10)))
    art = ring_art(120, 43, 24, 38, small=False, shadow=(1.6, 1.6, 150), orbit=(2.5, 200))
    bg.alpha_composite(art, (10, 4))
    d = ImageDraw.Draw(bg)
    x, y = 136, 36
    fs = 30   # as big as fits
    while d.textlength("PocketOS", font=font(FONTS, fs)) > w - x - 8: fs -= 1
    big = font(FONTS, fs)
    d.text((x, y), "Pocket", font=big, fill=INK)
    d.text((x + d.textlength("Pocket", font=big), y), "OS", font=big, fill=(0x0A, 0x87, 0xAE))
    tw = d.textlength("PocketOS", font=big)
    d.rounded_rectangle([x + 1, 78, x + tw, 80], radius=1, fill=(0x2A, 0xC4, 0xE6))
    d.text((x + 1, 85), "pocket organizer", font=font(FONTS_MED, 12), fill=(0x55, 0x6A, 0x7E))
    bg.convert("RGB").save(os.path.join(ROOT, "meta", "banner.png"))
    return bg

def chime():
    """A soft two-note chime (E6 then A6), 1.2 s, 22 kHz mono."""
    rate, out = 22050, []
    for i in range(int(rate * 1.2)):
        t = i / rate
        v = 0.0
        for start, f in ((0.0, 1318.5), (0.18, 1760.0)):
            if t >= start:
                u = t - start
                v += math.sin(2 * math.pi * f * u) * math.exp(-u * 4.0) * min(1.0, u * 200)
        out.append(int(max(-1, min(1, v * 0.35)) * 32767))
    with wave.open(os.path.join(ROOT, "meta", "banner.wav"), "wb") as wv:
        wv.setnchannels(1); wv.setsampwidth(2); wv.setframerate(rate)
        wv.writeframes(struct.pack("<%dh" % len(out), *out))

def previews(outdir, ic, bn):
    """4x nearest-neighbour enlargements, plus the icon at 1x on light and dark
    backgrounds like the HOME Menu's."""
    os.makedirs(outdir, exist_ok=True)
    for name, bgc in (("light", (0xE8, 0xEC, 0xF0)), ("dark", (0x30, 0x34, 0x3A))):
        b = Image.new("RGBA", ic.size, bgc + (255,))
        b.alpha_composite(ic)
        b.resize((192, 192), Image.NEAREST).save(os.path.join(outdir, "icon_4x_%s.png" % name))
        b.resize((384, 384), Image.NEAREST).save(os.path.join(outdir, "icon_8x_%s.png" % name))
        sheet = Image.new("RGBA", (120, 64), bgc + (255,))
        sheet.alpha_composite(ic, (8, 8)); sheet.alpha_composite(ic.resize((24, 24), Image.LANCZOS), (72, 20))
        sheet.resize((240, 128), Image.NEAREST).save(os.path.join(outdir, "icon_1x_%s_2x.png" % name))
        sheet.save(os.path.join(outdir, "icon_1x_%s.png" % name))
    bn.convert("RGB").resize((1024, 512), Image.NEAREST).save(os.path.join(outdir, "banner_4x.png"))
    bn.convert("RGB").save(os.path.join(outdir, "banner_1x.png"))

if __name__ == "__main__":
    os.makedirs(os.path.join(ROOT, "meta"), exist_ok=True)
    ic, bn = icon(), banner()
    chime()
    print("wrote icon.png, meta/banner.png, meta/banner.wav")
    if len(sys.argv) > 1:
        previews(sys.argv[1], ic, bn)
        print("previews in", sys.argv[1])
