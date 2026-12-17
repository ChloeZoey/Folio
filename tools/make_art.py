#!/usr/bin/env python3
"""Generates PocketOS's home-menu artwork (needs Pillow):
  icon.png          48x48 app icon (used for the .3dsx and the .cia)
  meta/banner.png   256x128 home-menu banner (for the .cia)
  meta/banner.wav   short chime played with the banner (for the .cia)
Run from anywhere: tools/make_art.py"""
import math, os, struct, wave
from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
FONT = "/usr/share/fonts/dejavu-sans-fonts/DejaVuSans-Bold.ttf"
TOP, BOTTOM = (0x2A, 0xC4, 0xE6), (0x07, 0x7A, 0xA3)

def gradient(w, h, a, b):
    img = Image.new("RGBA", (w, h))
    px = img.load()
    for y in range(h):
        t = y / max(1, h - 1)
        c = tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(3))
        for x in range(w):
            px[x, y] = c + (255,)
    return img

def tile(size):
    """The app tile: glossy rounded square with a little PDA and stylus."""
    s = size * 4
    img = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    mask = Image.new("L", (s, s), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, s - 1, s - 1], radius=s * 0.24, fill=255)
    img.paste(gradient(s, s, TOP, BOTTOM), (0, 0), mask)
    d = ImageDraw.Draw(img)
    # gloss
    gloss = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    ImageDraw.Draw(gloss).rounded_rectangle([s * .04, s * .04, s * .96, s * .5], radius=s * .2, fill=(255, 255, 255, 60))
    img = Image.alpha_composite(img, gloss)
    d = ImageDraw.Draw(img)
    # device body
    x0, y0, x1, y1 = s * .27, s * .16, s * .70, s * .86
    d.rounded_rectangle([x0, y0 + s * .02, x1, y1 + s * .02], radius=s * .07, fill=(0, 40, 60, 90))
    d.rounded_rectangle([x0, y0, x1, y1], radius=s * .07, fill=(255, 255, 255, 255))
    # screen
    d.rounded_rectangle([x0 + s * .05, y0 + s * .06, x1 - s * .05, y0 + s * .43], radius=s * .03, fill=(0xD8, 0xF2, 0xF9, 255))
    for i, w in enumerate([.26, .18, .22]):
        yy = y0 + s * (.13 + i * .09)
        d.rounded_rectangle([x0 + s * .09, yy, x0 + s * (.09 + w), yy + s * .035], radius=s * .017, fill=(0x0A, 0x87, 0xAE, 255))
    # buttons
    for i in range(3):
        cx = x0 + s * (.10 + i * .115)
        d.ellipse([cx, y1 - s * .2, cx + s * .07, y1 - s * .13], fill=(0x0A, 0x87, 0xAE, 255))
    # stylus
    d.line([s * .62, s * .9, s * .86, s * .38], fill=(0xFF, 0xC4, 0x3D, 255), width=int(s * .07))
    d.line([s * .62, s * .9, s * .655, s * .825], fill=(0x24, 0x30, 0x3C, 255), width=int(s * .07))
    return img.resize((size, size), Image.LANCZOS)

def icon():
    tile(48).save(os.path.join(ROOT, "icon.png"))

def banner():
    w, h = 256, 128
    img = gradient(w, h, (0xF7, 0xFA, 0xFD), (0xC8, 0xD8, 0xE6))
    grid = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    gd = ImageDraw.Draw(grid)
    for x in range(0, w, 16): gd.line([x, 0, x, h], fill=(0x4F, 0x73, 0x92, 26))
    for y in range(0, h, 16): gd.line([0, y, w, y], fill=(0x4F, 0x73, 0x92, 26))
    img = Image.alpha_composite(img, grid)
    t = tile(84)
    shadow = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    shadow.paste((14, 34, 51, 70), (14, 26), t.split()[3])
    img = Image.alpha_composite(img, shadow.filter(ImageFilter.GaussianBlur(3)))
    img.paste(t, (12, 22), t)
    d = ImageDraw.Draw(img)
    d.text((106, 38), "PocketOS", font=ImageFont.truetype(FONT, 26), fill=(0x24, 0x30, 0x3C))
    d.text((108, 72), "pocket organizer", font=ImageFont.truetype(FONT, 12), fill=(0x0A, 0x87, 0xAE))
    img.convert("RGB").save(os.path.join(ROOT, "meta", "banner.png"))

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

if __name__ == "__main__":
    os.makedirs(os.path.join(ROOT, "meta"), exist_ok=True)
    icon(); banner(); chime()
    print("wrote icon.png, meta/banner.png, meta/banner.wav")
