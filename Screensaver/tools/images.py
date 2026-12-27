#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Draws the images of the themes for a 4K screen: images.py <folder> [part]. The soft dots and the snow crystals follow the web
# wallpapers "Sternenhimmel" (after Glasshouse, Copyright (c) 2026 Rory Gallagher, MIT License) and "Schneefall".
# The interface draws two pixels for each of its units, so an image is about twice as large as the place it fills.
import math, os, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

out, part = sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else ""
os.makedirs(out, exist_ok=True)

def save(name, alpha, color, dither=False):
    a = np.clip(alpha, 0, 1).astype(np.float32)
    h, w = a.shape
    px = np.zeros((h, w, 4), np.uint8)
    px[..., :3] = np.clip(np.broadcast_to(np.asarray(color, np.float32), (h, w, 3)) * 255 + .5, 0, 255)
    noise = np.random.default_rng(len(name)).random((h, w), np.float32) - .5 if dither else 0  # against visible steps in soft areas
    if dither: noise *= 2.4 if name.startswith("glow") else 1.3
    px[..., 3] = np.clip(np.round(a * 255 + noise * (a > .0015)), 0, 255)
    if dither: px[px[..., 3] == 0] = 0  # smaller file; soft areas have no edge that this could spoil
    Image.fromarray(px, "RGBA").save(f"{out}/{name}.png", compress_level=9 if w * h < 300000 else 6)

def grid(n, m=None):
    y, x = np.mgrid[0:m or n, 0:n].astype(np.float32)
    return y - ((m or n) - 1) / 2, x - (n - 1) / 2
def dot(n, sigma, core=0.0):
    y, x = grid(n); r = np.hypot(x, y)
    return np.exp(-np.maximum(0, r - n * core) ** 2 / (2 * (n * sigma) ** 2)) * np.clip((n / 2 - r) / (n * .12), 0, 1)

def small():
    tints = {"blue": (.79, .88, 1), "white": (.97, .98, 1), "warm": (1, .92, .80)}
    for tint, color in tints.items():
        c = np.array(color)
        save(f"star_s_{tint}", dot(12, .13), c)
        save(f"star_m_{tint}", dot(20, .115), c)
        n = 64; y, x = grid(n); r = np.hypot(x, y)  # the few bright ones: a hard core, a soft halo and very fine rays
        rays = np.exp(-np.abs(x) / 5.5 - (y / .75) ** 2) + np.exp(-np.abs(y) / 5.5 - (x / .75) ** 2)
        core = np.exp(-(r / 2.6) ** 2)
        a = np.maximum(core, .34 * np.exp(-r / 5.0) + .40 * rays) * np.clip((n / 2 - r) / 8, 0, 1)
        t = core[..., None]
        save(f"star_l_{tint}", a, c * (1 - t) + t)
    # Shooting star: 38 degrees, head at (1160, 920) of 1200 x 960
    y, x = np.mgrid[0:960, 0:1200].astype(np.float32)
    ux, uy = math.cos(math.radians(38)), math.sin(math.radians(38))
    along = (1160 - x) * ux + (920 - y) * uy; across = (1160 - x) * uy - (920 - y) * ux
    k = np.clip(along / 1380, 0, 1); width = .9 + 3.0 * (1 - k) ** 1.5
    tail = np.exp(-across ** 2 / (2 * width ** 2)) * (1 - k) ** 2.2 * (along >= 0)
    haze = np.exp(-across ** 2 / (2 * (width * 4) ** 2)) * (1 - k) ** 3 * (along >= 0) * .16
    d2 = along ** 2 + across ** 2
    head = np.maximum(np.exp(-d2 / (2 * 4.5 ** 2)), .35 * np.exp(-np.sqrt(d2) / 13))
    t = np.clip(1 - k * 1.3, 0, 1)[..., None]
    save("meteor", np.maximum(np.maximum(tail * .95, haze), head), np.array([.62, .76, 1]) * (1 - t) + np.array([1, 1, 1]) * t)
    # Snow
    snow = (.93, .965, 1)
    save("flake_s", dot(10, .16, .04), snow)
    save("flake_m", dot(20, .13, .10), snow)
    save("flake_l", dot(48, .135, .05) * .95, snow)
    n = 160; y, x = grid(n); r = np.hypot(x, y) / (n / 2)
    save("flake_blur", np.clip((1 - r) * 3.2, 0, 1) ** 1.5 * (.72 + .28 * r ** 2), snow, True)
    rng = np.random.default_rng(6)
    for k in range(6):
        S = 128 * 6; im = Image.new("L", (S, S), 0); g = ImageDraw.Draw(im); m, R = S / 2, S * .46
        turn = rng.uniform(0, 60); branches = sorted(rng.uniform(.22, .86, 3 + k % 3)); plate = rng.uniform(.10, .24)
        def pen(a, b, w): g.line([a, b], fill=255, width=max(3, int(w))); [g.ellipse((p[0] - w / 2, p[1] - w / 2, p[0] + w / 2, p[1] + w / 2), fill=255) for p in (a, b)]
        for arm in range(6):
            t = math.radians(arm * 60 + turn)
            at = lambda px, py: (m + px * math.cos(t) - py * math.sin(t), m + px * math.sin(t) + py * math.cos(t))
            pen(at(0, 0), at(0, -R), S * .026)
            for i, b in enumerate(branches):
                l = R * (.40 - .30 * abs(b - .5)) * (.75 + .25 * ((i + k) % 2))
                for side in (-1, 1):
                    end = (side * l * .866, -R * b - l * .5)
                    pen(at(0, -R * b), at(*end), S * .018)
                    if l > R * .26: pen(at(end[0] * .55, -R * b - l * .275), at(end[0] * .55, -R * b - l * .275 - l * .34), S * .013)
            pen(at(-R * plate * .577, -R * plate), at(R * plate * .577, -R * plate), S * .018)
        for name, n in (("crystal", 72), ("crystal_s", 20)):  # near the size on the screen, or fine lines flicker
            a = np.asarray(im.resize((n, n), Image.LANCZOS), np.float32) / 255
            save(f"{name}_{k + 1}", np.maximum(np.clip(a * (1.05 if n == 72 else 1.5), 0, 1), .30 * dot(n, .13)), snow)
    # Rain
    for name, w, h, soft in (("drop_far", 24, 150, .8), ("drop_near", 44, 280, 1.15)):  # leaning like the way it falls
        y, x = np.mgrid[0:h, 0:w].astype(np.float32); t = y / (h - 1)
        a = np.exp(-((x - (w - 4 - (w - 8) * t)) ** 2) / (2 * soft ** 2)) * t ** 1.5 * np.clip((1 - t) * h / 5, 0, 1)
        save(name, a, (.76, .86, 1))
    y, x = np.mgrid[0:56, 0:180].astype(np.float32); r = np.hypot((x - 89.5) / 86, (y - 27.5) / 25)
    d = (r - .93) * 25
    shine = .55 + .45 * np.clip((y - 27.5) / 25, -1, 1)
    save("ripple", (np.exp(-(d / 1.5) ** 2) + .35 * np.exp(-((r - .60) * 25 / 1.6) ** 2)) * shine, (.74, .85, 1))
    n = 320; y, x = grid(n); r = np.hypot(x, y) / (n / 2 - 3)
    a = np.clip((1 - r) * 18, 0, 1) * (.62 + .38 * np.clip(r, 0, 1) ** 6)
    for name, c in (("light_amber", (1, .62, .24)), ("light_red", (1, .25, .22)), ("light_blue", (.32, .58, 1)), ("light_teal", (.25, .90, .80))): save(name, a, c, True)
    # Fireflies and sparks
    for name, n, halo, core, rim, edge, mid in (("firefly", 192, .115, .020, .50, (.66, 1, .16), (1, 1, .80)), ("firefly_far", 40, .13, .055, .55, (.72, 1, .25), (1, 1, .75)),
                                               ("ember_s", 20, .15, .10, 1.0, (1, .42, .08), (1, .82, .45)), ("ember_m", 52, .13, .07, .95, (1, .40, .07), (1, .90, .62)), ("ember_red", 52, .14, .065, .95, (1, .20, .04), (1, .60, .28))):
        h, c = dot(n, halo), dot(n, core); y, x = grid(n)
        wide = np.exp(-np.hypot(x, y) / (n * .11)) * np.clip((n / 2 - np.hypot(x, y)) / (n * .2), 0, 1) * .55
        t = c[..., None]
        save(name, np.maximum(np.maximum(h * rim * .7, wide), c), np.array(edge) * (1 - t) + np.array(mid) * t, n > 100)
    n = 160; y, x = grid(n); r = np.hypot(x, y) / (n / 2 - 2)
    save("ember_blur", np.clip((1 - r) * 5, 0, 1) * (.70 + .30 * np.clip(r, 0, 1) ** 4), (1, .36, .08), True)

def glows():
    for name, w, h, color, top, power in (("glow_fire", 1920, 640, (1, .27, .035), (.55, .05, .02), 2.0), ("glow_green", 1920, 420, (.10, .62, .40), (.04, .30, .30), 1.6), ("glow_night", 1920, 640, (.09, .30, .36), (.05, .12, .24), 1.7)):
        y, x = np.mgrid[0:h, 0:w].astype(np.float32)
        r = np.hypot((x - w / 2) / (w / 2), (h - 1 - y) / h)
        t = np.clip((h - 1 - y) / h * 1.4, 0, 1)[..., None]
        save(name, np.clip(1 - r, 0, 1) ** power * {"glow_fire": .80, "glow_green": .34, "glow_night": .22}[name], (np.array(color) / max(color)) * (1 - t) + (np.array(top) / max(top)) * t, True)

def aurora(index):  # a folded curtain seen from below: many thin rays along a winding line, their light added up
    rng = np.random.default_rng([11, 5, 23, 42][index]); W, H = 2400, 600
    n = 26000; t = np.linspace(0, 1, n)
    wave = lambda fs, sharp: sum(rng.uniform(.5, 1) / f ** sharp * np.sin(2 * math.pi * (f * t + rng.random())) for f in fs)
    x = (t + .040 * wave((2, 3, 5), .5) + .0085 * wave((9, 14, 21), .4)) * W * .98 + W * .01 + rng.normal(0, 4.5, n)  # a little spread, or the folds become needles
    base = H * (.80 + .050 * wave((1, 2, 3), .6) + .012 * wave((7, 11), .5))
    rays = np.zeros(n)
    for f, a in ((40, .5), (90, .6), (170, .5), (330, .35)): rays += a * np.interp(t * f, np.arange(f + 2), rng.random(f + 2))
    rays = .30 + .95 * (rays / 1.95) ** 1.8 * 1.6
    height = H * (.17 + .13 * np.interp(t * 60, np.arange(62), rng.random(62)) + .10 * np.clip(wave((2, 4), .5), 0, 1)) * (.7 + .5 * rays)
    side = np.clip(np.minimum(t, 1 - t) * 4.5, 0, 1); side = side * side * (3 - 2 * side)
    light = rays * side * (.55 + .45 * np.clip(.5 + .6 * wave((1, 3), .5), 0, 1))
    y = np.arange(H, dtype=np.float32)[:, None]
    rgb = np.zeros((H, W, 3), np.float32)
    ix = np.floor(x).astype(int); fx = (x - ix).astype(np.float32)
    order = np.arange(n)
    for first in range(0, n, 2600):
        q = order[first:first + 2600]
        up = (base[q] - y) / height[q]                 # 0 at the lower edge, growing upwards
        above = np.clip(up, 0, None)
        edge = 1 / (1 + np.exp(np.clip(-(base[q] - y) / 3.2, -40, 40)))
        body = edge * (np.exp(-above * 1.55) * .8 + .28 * np.exp(-((above - .10) / .13) ** 2)) * np.clip(1.25 - above * .22, 0, 1)
        w = (body * light[q]).astype(np.float32)
        green = w * np.exp(-(above * .62) ** 2); violet = w * (1 - np.exp(-(above * .60) ** 2)); fringe = w * np.exp(-((up - .02) / .05) ** 2)
        parts = (.12 * green + .85 * violet + .28 * fringe, 1.0 * green + .20 * violet + .1 * fringe, .48 * green + 1.25 * violet + .26 * fringe)
        for c in range(3):
            for add, f in ((0, 1 - fx[q]), (1, fx[q])):
                col = np.clip(ix[q] + add, 0, W - 1)
                m = np.zeros((W, H), np.float32)
                np.add.at(m, col, (parts[c] * f).T)
                rgb[..., c] += m.T
    rgb *= W / n
    k = np.exp(-np.arange(-6, 7) ** 2 / (2 * 1.6 ** 2)); k /= k.sum()   # rays are about three pixels wide
    rgb = np.apply_along_axis(lambda v: np.convolve(v, k, "same"), 1, rgb)
    rgb = 1 - np.exp(-rgb * 1.05)
    top = np.clip(np.arange(H) / (H * .42), 0, 1); rgb *= (top * top * (3 - 2 * top))[:, None, None].astype(np.float32)  # no ray may reach the upper edge
    a = rgb.max(2)
    save(f"aurora_{index + 1}", a * .96, rgb / np.maximum(a, 1e-4)[..., None], True)

def silhouettes():  # black against the light behind it
    rng = np.random.default_rng(9); W, H = 3840, 620
    im = Image.new("L", (W * 2, H * 2), 0); g = ImageDraw.Draw(im)
    X = np.arange(W * 2); hill = 2 * H - 130 - 56 * np.sin(X / 1500 + .6) - 30 * np.sin(X / 520 + 2) - 7 * np.sin(X / 90)
    g.polygon([(0, 2 * H)] + [(int(a), float(hill[a])) for a in range(0, 2 * W, 8)] + [(2 * W, float(hill[-1])), (2 * W, 2 * H)], fill=255)
    for i in range(330):
        cx = rng.uniform(-40, 2 * W + 40); far = i < 190
        h = rng.uniform(120, 260) if far else rng.uniform(260, 620) * (.62 + .38 * abs(math.sin(cx / 1300 + 1)))
        ground = hill[int(np.clip(cx, 0, 2 * W - 1))] + 24; lean = rng.uniform(-.012, .012)
        g.polygon([(cx - h * .010, ground), (cx + h * .010, ground), (cx + lean * h, ground - h)], fill=255)
        steps = int(h / 9)
        for s in range(steps):
            k = (s + rng.random() * .6) / steps                       # 0 top, 1 bottom
            if k > .93: continue
            y0 = ground - h * (1 - k); reach = h * (.018 + .185 * k ** .85) * rng.uniform(.62, 1.12); xm = cx + lean * h * (1 - k)
            for side in (-1, 1):
                r = reach * rng.uniform(.75, 1.1); drop = r * rng.uniform(.22, .48)
                g.polygon([(xm, y0 - h * .012), (xm + side * r * .55, y0 + drop * .42), (xm + side * r, y0 + drop), (xm + side * r * .5, y0 + drop * .78), (xm, y0 + h * .020)], fill=255)
    save("forest", np.asarray(im.resize((W, H), Image.LANCZOS), np.float32) / 255, (0, 0, 0))
    H = 460; im = Image.new("L", (W * 2, H * 2), 0); g = ImageDraw.Draw(im)
    g.rectangle((0, 2 * H - 60, 2 * W, 2 * H), fill=255)
    for i in range(3300):
        x = rng.uniform(-60, 2 * W + 60); h = rng.uniform(90, 300) * (.75 + .45 * math.sin(x / 830) * math.sin(x / 310 + 1)) + (rng.uniform(150, 420) if i % 45 == 0 else 0)
        bend = rng.normal(0, .26) * h; w = rng.uniform(3.5, 8)
        left, right = [], []
        for s in range(13):
            k = s / 12; px = x + bend * k * k; py = 2 * H - 40 - h * k * (1 - .12 * k * abs(bend) / h); hw = w * (1 - k) ** .8 + .5
            left.append((px - hw, py)); right.append((px + hw, py))
        g.polygon(left + right[::-1], fill=255)
        if i % 45 == 0:  # an ear of grass
            for s in range(22):
                k = 1 - s * .0105; px = x + bend * k * k; py = 2 * H - 40 - h * k * (1 - .12 * k * abs(bend) / h); sd = 1 if s % 2 else -1
                g.ellipse((px + sd * 3 - 3, py - 8, px + sd * 3 + 3, py + 5), fill=255)
    save("meadow", np.asarray(im.resize((W, H), Image.LANCZOS), np.float32) / 255, (0, 0, 0))

jobs = {"small": small, "glows": glows, "silhouettes": silhouettes, **{f"aurora{i}": (lambda i=i: aurora(i)) for i in range(4)}}
if part: jobs[part]()
else:
    import subprocess
    running = [subprocess.Popen([sys.executable, __file__, out, j]) for j in jobs]
    if any([r.wait() for r in running]): raise SystemExit("an image is missing")
