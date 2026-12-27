#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# preview.py prepare <images>  |  preview.py finish <folder>: helper of tools/preview.sh
import math, os, struct, sys
import numpy as np
from PIL import Image, ImageDraw
if sys.argv[1] == "prepare":
    for f in os.listdir(sys.argv[2]):
        if f.endswith((".png", ".jpg")):
            im = Image.open(f"{sys.argv[2]}/{f}").convert("RGBA")
            open(f"{sys.argv[2]}/{f[:-4]}.raw", "wb").write(struct.pack("<ii", *im.size) + im.tobytes())
else:
    d = sys.argv[2]
    for n in range(1, 13):
        im = Image.frombytes("RGB", (3840, 2160), open(f"{d}/{n}.raw", "rb").read())
        im.save(f"{d}/{n}.png")
        os.remove(f"{d}/{n}.raw")
        # A piece of the picture for the menu, so that small things can still be seen
        name, box = {1: ("stars", (700, 200, 1660, 740)), 2: ("snow", (1200, 300, 2160, 840)), 3: ("rain", (600, 940, 2520, 2020)), 4: ("fireflies", (900, 1080, 2820, 2160)),
                     5: ("aurora", (0, 0, 3840, 2160)), 6: ("embers", (900, 800, 3318, 2160)),
                     7: ("deep_sea", (0, 0, 3840, 2160)), 8: ("fireworks", (0, 0, 3840, 2160)), 9: ("blossoms", (300, 0, 3500, 1800)), 10: ("code", (900, 500, 2820, 1580)),
                     11: ("planet", (560, 300, 3440, 1920)), 12: ("lanterns", (0, 0, 3840, 2160))}[n]
        os.makedirs(f"{d}/../thumbs", exist_ok=True)
        brighter = lambda v: min(255, int(v * 1.35))
        im.crop(box).resize((416, 234), Image.LANCZOS).point(brighter).save(f"{d}/../thumbs/{name}.jpg", quality=85)
        # The background of the menu: never made larger than it is
        cx, cy, w = (box[0] + box[2]) / 2, (box[1] + box[3]) / 2, max(1920, box[2] - box[0]); h = w * 9 / 16
        x, y = min(max(cx - w / 2, 0), 3840 - w), min(max(cy - h / 2, 0), 2160 - h)
        im.crop((int(x), int(y), int(x + w), int(y + h))).resize((1920, 1080), Image.LANCZOS).point(brighter).save(f"{d}/../thumbs/big_{name}.jpg", quality=84, optimize=True)
    # The icon: a crescent moon over a starry sky, like a screen that has gone to sleep
    n = 2048
    y, x = np.mgrid[0:n, 0:n] / n
    low, high = np.array([44, 58, 120.]), np.array([8, 10, 24.])
    k = np.clip(y * 1.05 - .05 + .12 * (x - .5), 0, 1)[..., None] ** 1.6
    sky = high * (1 - k) + low * k
    glow = np.exp(-(((x - .47) ** 2 + (y - .50) ** 2) / (2 * .23 ** 2)))[..., None] * .34
    sky = sky * (1 - glow) + np.array([120, 150, 235.]) * glow
    icon = Image.fromarray(np.clip(sky, 0, 255).astype(np.uint8), "RGB")
    moon = Image.new("L", (n, n), 0)
    g = ImageDraw.Draw(moon)
    def disc(cx, cy, r, v): g.ellipse(((cx - r) * n, (cy - r) * n, (cx + r) * n, (cy + r) * n), fill=v)
    disc(.46, .52, .285, 255); disc(.585, .415, .245, 0)
    def star(cx, cy, r):  # four points
        g.polygon([(n * (cx + r * (1 if i % 2 == 0 else .24) * math.sin(i * math.pi / 4)), n * (cy - r * (1 if i % 2 == 0 else .24) * math.cos(i * math.pi / 4))) for i in range(8)], fill=255)
    star(.655, .385, .088); star(.795, .225, .048); star(.80, .555, .038)
    for cx, cy, r in ((.20, .19, .009), (.42, .13, .007), (.13, .43, .007), (.87, .40, .008), (.72, .78, .008), (.22, .83, .008), (.88, .72, .006)): disc(cx, cy, r, 210)
    icon.paste(Image.new("RGB", (n, n), (240, 245, 255)), (0, 0), moon)
    icon = icon.resize((512, 512), Image.LANCZOS)
    icon.save(f"{d}/../thumbs/icon512.png", optimize=True)
    round_ = Image.new("L", (n, n), 0)
    ImageDraw.Draw(round_).rounded_rectangle((0, 0, n - 1, n - 1), int(n * .22), fill=255)
    icon.putalpha(round_.resize((512, 512), Image.LANCZOS))
    icon.resize((128, 128), Image.LANCZOS).save(f"{d}/../thumbs/icon.png")
