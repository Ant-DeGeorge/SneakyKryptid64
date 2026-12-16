#!/usr/bin/env python3
"""Draw the HUD icons, button glyphs and title logo as PNGs for mksprite.

Icons copy the browser prototype's pixel-art SVGs (16x16 grid). The logo is set in
Luckiest Guy (SIL OFL) with a rust drop shadow, like the prototype's title screen.
Usage: python3 tools/gen_sprites.py assets/sprites assets/fonts/LuckiestGuy.ttf
"""
import sys, os
from PIL import Image, ImageDraw, ImageFont, ImageFilter

out, ttf = sys.argv[1], sys.argv[2]
os.makedirs(out, exist_ok=True)

def icon(name, rects, size=16, outline=True):
    im = Image.new("RGBA", (size, size), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    for x, y, w, h, c in rects:
        d.rectangle([x, y, x + w - 1, y + h - 1], fill=c)
    if outline:  # 1 px black outline like the drop-shadowed SVGs
        a = im.split()[3]
        grow = a.filter(ImageFilter.MaxFilter(3))
        base = Image.new("RGBA", (size, size), (0, 0, 0, 0)); base.putalpha(grow)
        base = Image.composite(Image.new("RGBA", (size, size), (0, 0, 0, 255)), base, grow)
        base.alpha_composite(im); im = base
    im.save(os.path.join(out, name + ".png"))

def paw(on):
    c = "#ff9a2a" if on else "#3a2a1a"
    return [(4, 8, 8, 6, c), (5, 7, 6, 1, c), (2, 4, 3, 3, c), (11, 4, 3, 3, c), (5, 1, 2, 4, c), (9, 1, 2, 4, c)]
icon("paw_on", paw(True)); icon("paw_off", paw(False))
icon("crate", [(2, 3, 12, 11, "#ffc93a"), (2, 3, 12, 2, "#a8741c"), (2, 12, 12, 2, "#a8741c"), (2, 3, 2, 11, "#a8741c"), (12, 3, 2, 11, "#a8741c"),
               (5, 6, 2, 2, "#a8741c"), (7, 8, 2, 2, "#a8741c"), (9, 10, 2, 2, "#a8741c"), (4, 5, 2, 1, "#fff0a0")])
icon("critter", [(3, 4, 10, 9, "#5fcf3a"), (2, 1, 3, 5, "#5fcf3a"), (11, 1, 3, 5, "#5fcf3a"), (5, 7, 2, 2, "#111111"), (9, 7, 2, 2, "#111111"),
                 (6, 10, 4, 1, "#e8f8e0"), (3, 2, 1, 2, "#b8ffb0"), (12, 2, 1, 2, "#b8ffb0")])
icon("energy", [(2, 6, 10, 5, "#ffc93a"), (12, 7, 3, 3, "#7fd0ff"), (4, 11, 3, 4, "#a8741c"), (3, 7, 2, 2, "#a8741c")])
icon("antler", [(7, 8, 2, 7, "#c8c0a8"), (3, 2, 1, 7, "#c8c0a8"), (12, 2, 1, 7, "#c8c0a8"), (3, 8, 4, 1, "#c8c0a8"), (9, 8, 4, 1, "#c8c0a8"),
                (1, 4, 2, 1, "#c8c0a8"), (13, 4, 2, 1, "#c8c0a8"), (6, 10, 1, 1, "#9dff6a"), (9, 10, 1, 1, "#9dff6a")])

# Button glyphs, N64 colours: A blue, B green, Z grey, START red, C yellow
def button(name, label, fill, w=13, h=13, round_=True):
    S = 4
    im = Image.new("RGBA", (w * S, h * S), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    if round_: d.ellipse([0, 0, w * S - 1, h * S - 1], fill=(0, 0, 0, 255)); d.ellipse([S, S, w * S - 1 - S, h * S - 1 - S], fill=fill)
    else: d.rounded_rectangle([0, 0, w * S - 1, h * S - 1], radius=3 * S, fill=(0, 0, 0, 255)); d.rounded_rectangle([S, S, w * S - 1 - S, h * S - 1 - S], radius=2 * S, fill=fill)
    f = ImageFont.truetype(ttf, int((h - 3) * S))
    bb = d.textbbox((0, 0), label, font=f)
    d.text(((w * S - (bb[2] - bb[0])) / 2 - bb[0], (h * S - (bb[3] - bb[1])) / 2 - bb[1]), label, font=f, fill=(255, 255, 255, 255))
    im.resize((w, h), Image.LANCZOS).save(os.path.join(out, name + ".png"))
button("btn_a", "A", (47, 111, 224, 255)); button("btn_b", "B", (47, 168, 74, 255))
button("btn_z", "Z", (120, 120, 132, 255), 13, 13, False); button("btn_start", "START", (200, 50, 40, 255), 34, 11, False)
button("btn_c", "C", (230, 190, 40, 255))

# Title logo
def logo():
    W, H = 288, 108
    big = ImageFont.truetype(ttf, 44); small = ImageFont.truetype(ttf, 50)
    im = Image.new("RGBA", (W, H), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    lines = [("SNEAKY", 6), ("KRYPTID", 52)]
    def draw_text(txt, y, fill, dx=0, dy=0, font=big, x=None):
        bb = d.textbbox((0, 0), txt, font=font); w = bb[2] - bb[0]
        xx = (W - 70 - w) // 2 if x is None else x
        d.text((xx + dx - bb[0], y + dy), txt, font=font, fill=fill)
    for txt, y in lines:
        for o in range(1, 7): draw_text(txt, y, (0, 0, 0, 255), o, o)
        for o in range(1, 4): draw_text(txt, y, (122, 58, 34, 255), o, o)
        for ox in (-1, 0, 1):
            for oy in (-1, 0, 1): draw_text(txt, y, (0, 0, 0, 255), ox, oy)
        draw_text(txt, y, (255, 201, 58, 255))
    # "64" in cyan, right side
    x64 = W - 64
    for o in range(1, 6): draw_text("64", 26, (0, 0, 0, 255), o, o, small, x64)
    for o in range(1, 3): draw_text("64", 26, (16, 32, 74, 255), o, o, small, x64)
    draw_text("64", 26, (143, 224, 255, 255), 0, 0, small, x64)
    im.save(os.path.join(out, "logo.png"))
logo()

# Small soft shadow blob and a round particle (white, tinted at runtime)
sh = Image.new("RGBA", (32, 32), (0, 0, 0, 0)); d = ImageDraw.Draw(sh)
for r in range(16, 0, -1):
    d.ellipse([16 - r, 16 - r, 15 + r, 15 + r], fill=(0, 0, 0, int(150 * (1 - r / 17) ** 0.6)))
sh.save(os.path.join(out, "shadow.png"))
print("sprites written to", out)
