#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# example.py: draws the pictures of examples/Autumn.  example.py test <folder>: large and difficult pictures for the tests
import io, math, struct, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
if len(sys.argv) > 1:
    d = sys.argv[2]
    for i, (w, h, name) in enumerate(((5200, 3900, "1 four to three.jpg"), (3840, 2160, "2 fits.png"), (1280, 720, "3 small.jpg"), (3000, 4000, "4 upright.jpg"))):
        y, x = np.mgrid[0:h, 0:w].astype(np.float32); c = .5 + .5 * np.sin(np.hypot(x - w * .5, y - h * .5) / (h * .05))
        a = np.stack([c * (60 + 60 * i), 40 + 120 * x / w, 160 * y / h], -1); a[:h // 30] = (255, 0, 0); a[:, :w // 30] = (0, 255, 0)  # a red edge above, a green one on the left
        im = Image.fromarray(a.astype(np.uint8))
        if i == 3:  # as a phone stores it: lying on its side, with a note
            exif = Image.Exif(); exif[0x112] = 6; im.rotate(90, expand=True).save(f"{d}/{name}", quality=90, exif=exif)
        else: im.save(f"{d}/{name}", quality=90) if name.endswith("jpg") else im.save(f"{d}/{name}")
    open(f"{d}/5 broken.jpg", "wb").write(b"\xff\xd8\xff\xe0 this is no picture")
    raise SystemExit
out = "examples/Autumn"; rng = np.random.default_rng(4)
def noise(w, h, cells, octaves=5):
    a = np.zeros((h, w), np.float32); total = 0
    for o in range(octaves):
        n = cells * 2 ** o; g = Image.fromarray((rng.random((max(2, n * h // w) + 1, n + 1)) * 255).astype(np.uint8)).resize((w, h), Image.BICUBIC); a += np.asarray(g, np.float32) / 255 * .5 ** o; total += .5 ** o
    return a / total
# A forest in the evening light: trunks in several depths, mist between them
W, H = 3840, 2160; y, x = np.mgrid[0:H, 0:W].astype(np.float32); sun = np.exp(-(((x - W * .62) / 1100) ** 2 + ((y - H * .50) / 720) ** 2))
rgb = np.array([.10, .035, .02]) + np.array([1.0, .47, .13]) * sun[..., None] * .95
for depth in range(5):
    im = Image.new("L", (W, H), 0); g = ImageDraw.Draw(im); k = depth / 4; horizon = H * (.70 + .07 * depth)
    ground = horizon + 26 * np.sin(np.arange(W) / (300 - 30 * depth) + depth * 2) + 60 * (noise(W, 4, 6)[0] - .5)
    g.polygon([(0, H)] + [(i, float(ground[i])) for i in range(0, W, 6)] + [(W, H)], fill=255)
    for t in range(int(34 - 6.3 * depth)):
        cx = rng.uniform(-60, W + 60); wide = (10 + 90 * k ** 1.7) * rng.uniform(.7, 1.3); lean = rng.uniform(-.03, .03); foot = float(ground[int(np.clip(cx, 0, W - 1))]) + 30
        left, right = [], []
        for s in range(41):
            yy = foot - (foot + 40) * s / 40; q = s / 40; ww = wide * (1 - .45 * q) * .5 + wide * .7 * math.exp(-q * 26); mx = cx + lean * (foot - yy) + wide * .10 * math.sin(q * 9 + t)
            left.append((mx - ww, yy)); right.append((mx + ww, yy))
        g.polygon(left + right[::-1], fill=255)
        for b in range(int(5 + 4 * k)):  # branches
            q = rng.uniform(.38, .97); yy = foot - (foot + 40) * q; px, py, a, th = cx + lean * (foot - yy), yy, -math.pi / 2 + rng.choice((-1, 1)) * rng.uniform(.6, 1.2), wide * .24 * (1.2 - q)
            for s in range(26): nx, ny = px + 15 * (1 + k) * math.cos(a), py + 15 * (1 + k) * math.sin(a); g.line([(px, py), (nx, ny)], fill=255, width=max(1, int(th * (1 - s / 26)))); px, py = nx, ny; a += rng.normal(0, .12)
    m = np.asarray(im.filter(ImageFilter.GaussianBlur(3.2 - 2.6 * k)), np.float32)[..., None] / 255
    tone = np.array([.40, .15, .055]) * (1 - k) ** 1.6 * (.35 + .9 * sun[..., None]) + np.array([.012, .006, .006])
    rgb = rgb * (1 - m) + tone * m
    if depth < 4: mist = (np.exp(-((y - horizon) / 190) ** 2) * (.35 + .9 * noise(W, H, 5)) * .34 * (1 - k * .6) * (.25 + sun))[..., None]; rgb = rgb * (1 - mist) + np.array([1, .52, .20]) * mist
rgb = rgb * (.80 + .20 * (1 - ((x / W - .5) ** 2 + (y / H - .5) ** 2) * 2))[..., None] + (rng.random((H, W, 1)) - .5) / 255 * 1.5
Image.fromarray((np.clip(rgb, 0, 1) ** .95 * 255).astype(np.uint8)).save(f"{out}/forest.jpg", quality=88)
# Two maple leaves
for i, (name, c0, c1, turn) in enumerate((("leaf_red.png", (.93, .25, .08), (.62, .07, .04), 24), ("leaf_gold.png", (1, .68, .14), (.82, .36, .05), -50))):
    n = 1600; tips = [(0, 1.0), (22, .50), (47, .88), (68, .42), (98, .74), (124, .34), (150, .40), (172, .16)]; pts = []
    whole = [(a, r) for a, r in tips] + [(360 - a, r) for a, r in tips[::-1] if a]
    for j, (a, r) in enumerate(whole):  # small teeth between the large tips
        b, s = whole[(j + 1) % len(whole)]; b = b if b > a else b + 360
        for q in range(8):
            f = q / 8; rr = r + (s - r) * f + (.045 if q % 2 else 0) * min(r, s) * 1.6; w = math.radians(a + (b - a) * f); pts.append((n / 2 + n * .44 * rr * math.sin(w), n * .56 - n * .44 * rr * math.cos(w)))
    im = Image.new("L", (n, n), 0); ImageDraw.Draw(im).polygon(pts, fill=255); a = im.filter(ImageFilter.GaussianBlur(9)).point(lambda v: 255 if v > 118 else 0)
    ImageDraw.Draw(a).line([(n / 2, n * .56), (n / 2 + 20, n * .80), (n / 2 + 64, n * .985)], fill=255, width=17, joint="curve")
    v = Image.new("L", (n, n), 0); g = ImageDraw.Draw(v)
    for t, r in tips[:6:2] + [(360 - t, r) for t, r in tips[2:6:2]]:
        w = math.radians(t); ex, ey = n / 2 + n * .41 * r * math.sin(w), n * .56 - n * .41 * r * math.cos(w); g.line([(n / 2, n * .56), (ex, ey)], fill=255, width=9)
        for q in (.35, .55, .75):
            for side in (-1, 1): px, py = n / 2 + (ex - n / 2) * q, n * .56 + (ey - n * .56) * q; g.line([(px, py), (px + n * .11 * r * math.sin(w + side * .75), py - n * .11 * r * math.cos(w + side * .75))], fill=170, width=5)
    v = np.asarray(v.filter(ImageFilter.GaussianBlur(2)), np.float32)[..., None] / 255; y, x = np.mgrid[0:n, 0:n] / n; d = np.clip(np.hypot(x - .5, y - .56) / .45, 0, 1)[..., None]
    col = np.array(c0) * (1 - d) + np.array(c1) * d; col = col * (.80 + .4 * noise(n, n, 7)[..., None]); col = col * (1 - .45 * v) + np.array((1, .80, .42)) * .45 * v
    leaf = Image.fromarray(np.dstack([np.clip(col, 0, 1) * 255, np.asarray(a, np.float32)]).astype(np.uint8), "RGBA").convert("RGBa").resize((400, 400), Image.LANCZOS).rotate(turn, Image.BICUBIC).convert("RGBA"); leaf.save(f"{out}/{name}", optimize=True)
