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

def lines(shape, x, y, light, soft):  # many thin lines as points (x, y) whose light adds up, then a little blur
    h, w = shape; m = np.zeros(shape, np.float32)
    ix, iy = np.floor(x).astype(int), np.floor(y).astype(int); fx, fy = x - ix, y - iy
    for ax, wx in ((0, 1 - fx), (1, fx)):
        for ay, wy in ((0, 1 - fy), (1, fy)):
            ok = (ix + ax >= 0) & (ix + ax < w) & (iy + ay >= 0) & (iy + ay < h)
            np.add.at(m, ((iy + ay)[ok], (ix + ax)[ok]), (light * wx * wy)[ok].astype(np.float32))
    return blur(m, soft)
def blur(m, soft):
    n = int(soft * 3) + 1; k = np.exp(-np.arange(-n, n + 1) ** 2 / (2 * soft ** 2)).astype(np.float32); k /= k.sum()
    for axis in (0, 1): m = np.apply_along_axis(lambda v: np.convolve(v, k, "same"), axis, m)
    return m
def shrink(a, n):  # n x n points to one
    h, w = a.shape[0] // n, a.shape[1] // n
    return a[:h * n, :w * n].reshape(h, n, w, n, *a.shape[2:]).mean((1, 3))
def noise(rng, w, h, cells, octaves=5, stretch=1):  # soft clouds, 0 to 1
    out = np.zeros((h, w), np.float32); total = 0
    for o in range(octaves):
        cx = max(2, int(cells * 2 ** o / stretch)); cy = max(2, int(cells * 2 ** o * h / w))
        g = Image.fromarray((rng.random((cy + 1, cx + 1)) * 255).astype(np.uint8)).resize((w, h), Image.BICUBIC)
        out += np.asarray(g, np.float32) / 255 * .55 ** o; total += .55 ** o
    return out / total

def sea():
    W, H, cx, cy, A, B = 900, 1300, 450, 330, 285, 245
    y, x = np.mgrid[0:H, 0:W].astype(np.float32); u, v = (x - cx) / A, (y - cy) / B
    for index, (rim, inner, core) in enumerate((((.35, .85, 1), (.20, .45, 1), (1, .55, .95)), ((1, .50, .85), (.60, .28, 1), (1, .80, .55)))):
        rng = np.random.default_rng(40 + index)
        flat = np.sqrt(np.clip(1 - np.minimum(v, 0) ** 2, 1e-4, 1)); wide = np.where(v < 0, flat, 1 - .42 * np.clip(v / .30, 0, 1) ** 2)
        lon = np.arcsin(np.clip(u / wide, -1, 1)); hem = .20 + .055 * np.abs(np.sin(lon * 7))
        side = np.clip((wide - np.abs(u)) * A / 2, 0, 1) * np.clip((hem - v) * B / 2.5, 0, 1) * (v > -1)
        r = np.clip(np.abs(u) / np.maximum(wide, 1e-3), 0, 1); shell = np.clip(np.hypot(u, np.minimum(v, 0) * 1.0), 0, 1)
        skin = .10 + .16 * r ** 3 + .62 * shell ** 9
        ribs = np.clip(np.cos(lon * 14), 0, 1) ** 10 * np.clip((v + .85) / .9, 0, 1) * .16
        band = np.exp(-((v - hem + .05) / .035) ** 2) * .55 + np.exp(-((v + .02) / .05) ** 2) * .10
        organ = 0
        for q in (.5, 2.2, 3.7, 5.3):  # four horseshoes around the middle, seen at a slant and open towards it
            ox, oy = .30 * math.cos(q), .115 * math.sin(q); e, f = (u - ox) / .165, (v + .40 - oy) / .085
            away = 1 / (1 + np.exp(-np.clip((e * math.cos(q) + f * math.sin(q) + .35) * 5, -40, 40)))
            organ = np.maximum(organ, np.exp(-((np.hypot(e, f) - 1) / .30) ** 2) * away * (.42 + .20 * math.sin(q)))
        glow = np.exp(-(u ** 2 + ((v + .30) / .75) ** 2) * 3.2) * .30
        a = side * (skin + ribs + band); warm = side * (organ + glow)
        px, py, pl = [], [], []
        for i in range(34):   # the thin ones hang from the hem
            t = np.linspace(0, 1, 2600); s = (i + rng.uniform(.1, .9)) / 17 - 1; length = rng.uniform(430, 900) * (1 - .30 * abs(s))
            sway = sum(rng.uniform(8, 26) / f * np.sin(2 * math.pi * (f * t * rng.uniform(.7, 1.1) + rng.random())) for f in (1, 2, 3, 5))
            px.append(cx + s * A * .78 * (1 - .22 * t) + (sway - sway[0]) * np.clip(t * 3, 0, 1)); py.append(cy + B * .19 + length * t); pl.append(rng.uniform(.10, .30) * (1 - t) ** 1.1 * length / 700)
        thin = lines((H, W), np.concatenate(px), np.concatenate(py), np.concatenate(pl), 1.1) * 3.4
        px, py, pl = [], [], []
        for arm in range(5):  # the frilly ones in the middle
            s = (arm - 2) * .15 + rng.uniform(-.03, .03); length = rng.uniform(420, 720); ph = rng.random(4)
            t = np.linspace(0, 1, 2200); line = sum(rng.uniform(12, 30) / f * np.sin(2 * math.pi * (f * t + ph[f])) for f in (1, 2, 3))
            for k in range(26):
                e = (k / 25 - .5) * 2; frill = (30 * (1 - t) ** .7 + 5) * e * (.75 + .45 * np.sin(2 * math.pi * (11 * t + ph[0] + .10 * k)))
                px.append(cx + s * A * (1 - .1 * t) + (line - line[0]) * np.clip(t * 2, 0, 1) + frill); py.append(cy + B * .05 + length * t); pl.append(.055 * np.clip(t * 9, 0, 1) * (1 - t) ** 1.3 * (.5 + .9 * abs(e)))
        arms = lines((H, W), np.concatenate(px), np.concatenate(py), np.concatenate(pl), 1.3) * 3.0
        halo = np.exp(-np.hypot(u * .95, (v + .25) * 1.0) ** 2 * 1.1) * .10 * np.clip(np.minimum(np.minimum(x, W - x), y) / 120, 0, 1)
        rgb = sum(m[..., None] * np.array(c, np.float32) for m, c in ((a, rim), (warm, core), (thin, rim), (arms, tuple((p + q) / 2 for p, q in zip(inner, core))), (halo, inner)))
        rgb = 1 - np.exp(-rgb * 1.25); alpha = np.maximum(rgb.max(2), 1e-4)
        rgb = rgb / alpha[..., None]
        save(f"jelly_{index + 1}", alpha, rgb, True)
        im = Image.open(f"{out}/jelly_{index + 1}.png").convert("RGBa")
        for name, w in (("m", 420), ("s", 190)): im.resize((w, w * H // W), Image.LANCZOS).convert("RGBA").save(f"{out}/jelly_{name}_{index + 1}.png")
    c = dot(24, .11, .02)
    save("plankton", np.maximum(c, .5 * dot(24, .20)), (.55, .92, 1))
    w, h = 1920, 900; y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    for index in range(2):  # light falling in from above
        rng = np.random.default_rng(70 + index); from_x, from_y = w * (.42 + .16 * index), -420
        angle = np.arctan2(x - from_x, y - from_y); light = np.zeros((h, w), np.float32)
        for i in range(15): light += rng.uniform(.25, 1) * np.exp(-((angle - rng.uniform(-.85, .85)) / rng.uniform(.012, .05)) ** 2)
        fall = np.clip(1 - y / h, 0, 1) ** 1.7 * np.clip(np.minimum(x, w - x) / 260, 0, 1)
        save(f"glow_rays_{index + 1}", light * fall * .17, (.22, .62, 1), True)
    save("glow_sea", np.clip(1 - np.hypot((x - w / 2) / (w * .56), y / h), 0, 1) ** 1.9 * .34, (.06, .42, .95), True)

def fireworks():
    for name, edge in (("gold", (1, .62, .16)), ("red", (1, .22, .16)), ("blue", (.30, .55, 1)), ("green", (.28, 1, .42)), ("violet", (.82, .34, 1))):
        for size, n in (("l", 40), ("s", 16)):
            core = dot(n, .075 if n == 40 else .12, .03); wide = np.maximum(dot(n, .15) * .55, np.exp(-np.hypot(*grid(n)) / (n * .11)) * .5 * np.clip((n / 2 - np.hypot(*grid(n))) / (n * .2), 0, 1))
            t = core[..., None]
            save(f"spark_{size}_{name}", np.maximum(wide, core), np.array(edge) * (1 - t) + (np.array(edge) * .3 + .7) * t)
    n = 1040; tint = {"gold": (1, .60, .18), "red": (1, .20, .12), "blue": (.26, .50, 1), "green": (.22, 1, .38), "violet": (.80, .30, 1)}
    for index, (outer, inner) in enumerate((("gold", "gold"), ("red", "gold"), ("blue", "violet"), ("green", "gold"), ("violet", "blue"))):
        rng = np.random.default_rng(90 + index); light = np.zeros((n, n, 3), np.float32); hot = np.zeros((n, n), np.float32)
        for color, count, size, start in ((outer, 170, .92, .30), (inner, 80, .50, .22)):
            px, py, pl = [], [], []
            for i in range(count):
                z, a = rng.uniform(-1, 1), rng.uniform(0, 2 * math.pi); flat = math.sqrt(1 - z * z); R = n / 2 * size * rng.uniform(.90, 1.02); t = np.linspace(start * rng.uniform(.6, 1.3), 1, 520)
                px.append(n / 2 + R * flat * math.cos(a) * t); py.append(n / 2 + R * z * t + n * .018 * t ** 3); pl.append((.05 + .95 * ((t - t[0]) / (1 - t[0])) ** 2.2) * rng.uniform(.5, 1) * (.35 + .65 * R * math.hypot(flat * math.cos(a), z) / (n / 2 * size)))
            fine = lines((n, n), np.concatenate(px), np.concatenate(py), np.concatenate(pl), 1.0); wide = blur(fine, 5)
            light += (fine * 2.4 + wide * 2.2)[..., None] * np.array(tint[color], np.float32); hot += fine * .8
        rgb = 1 - np.exp(-(light + (np.clip(hot, 0, 2) ** 1.5)[..., None])); alpha = np.maximum(rgb.max(2), 1e-4); save(f"burst_{index + 1}", np.round(alpha * 63) / 63, np.round(rgb / alpha[..., None] * 15) / 15)  # fewer steps: a third of the size, and nobody sees it in thin lines
    n = 640; y, x = grid(n); r = np.hypot(x, y) / (n / 2)
    save("glow_flash", np.clip(1 - r, 0, 1) ** 2.4 * .75, (1, .86, .66), True)
    w, h = 1920, 420; y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    save("glow_city", np.clip(1 - np.hypot((x - w / 2) / (w * .56), (h - 1 - y) / h), 0, 1) ** 1.8 * .36, (1, .50, .22), True)
    rng = np.random.default_rng(12); W, H = 3840, 460; im = np.zeros((H, W, 4), np.float32)  # houses with a few lights on
    for layer, (count, low, high, tone) in enumerate(((64, 120, 330, .050), (58, 60, 230, .0))):
        for i in range(count):
            w = int(rng.uniform(50, 150)); left = int(rng.uniform(-60, W)); tall = rng.uniform(low, high) * (.62 + .38 * math.sin(left / 520 + layer * 2) ** 2) + (rng.random() < .10) * 90 * (1 - layer)
            top = int(H - tall); a, b = max(0, left), min(W, left + w)
            if b <= a: continue
            im[top:, a:b, :3] = (tone * .9, tone * .8, tone * 1.1); im[top:, a:b, 3] = 1
            if rng.random() < .35 and b - a > 40: mid = (a + b) // 2; im[max(0, top - int(rng.uniform(20, 70))):top, mid - 1:mid + 2, 3] = 1  # a mast
            step, wide_, lit = int(rng.uniform(13, 18)), int(rng.uniform(5, 8)), rng.uniform(.04, .30)
            for yy in range(top + 12, H - 8, step + 3):
                for xx in range(a + 9, b - 11, step):
                    if rng.random() < lit: im[yy:yy + 8, xx:xx + wide_, :3] = np.array(((1, .74, .38), (1, .86, .62), (.72, .84, 1))[int(rng.choice(3, p=(.6, .3, .1)))]) * rng.uniform(.25, .75)
    save("skyline", im[..., 3], im[..., :3])

def petal(n, turn, squeeze=1.0):  # one petal of a cherry blossom, with the notch at its tip: shape and light
    S = n * 6; y, x = np.mgrid[0:S, 0:S].astype(np.float32) / S * 2 - 1; t = math.radians(turn)
    a, b = (x * math.cos(t) + y * math.sin(t)) / squeeze, -x * math.sin(t) + y * math.cos(t)
    k = np.clip((b + .88) / 1.72, 0, 1)            # 0 at the tip, 1 at the foot
    half = .60 * np.clip(np.sin(math.pi * k ** .62), 0, 1) ** .80 * (1 - .38 * k)
    notch = b + .88 - .22 * np.clip(1 - np.abs(a) / .15, 0, 1)
    shape = np.clip(np.minimum((half - np.abs(a)) * S / 5, notch * S / 5), 0, 1) * (b < .84)
    veins = .05 * np.cos(np.arctan2(a, 1.1 - b) * 46) * np.clip(k * 1.4, 0, 1)
    light = np.clip(1.0 - .42 * k + veins - .20 * (a / .6) - .10 * np.abs(a / .6) ** 2, 0, 1.1)
    return shrink(shape, 6), shrink(shape * light, 6) / np.maximum(shrink(shape, 6), 1e-3), shrink(shape * k, 6) / np.maximum(shrink(shape, 6), 1e-3)
def rosy(light, k): return np.clip(light[..., None] * (np.array([1, .84, .90]) * (1 - k[..., None]) + np.array([.98, .50, .66]) * k[..., None]), 0, 1)
def blossoms():
    rng = np.random.default_rng(21)
    for i in range(6):
        for name, n in (("petal", 72), ("petal_s", 26)):
            a, l, k = petal(n, i * 60 + rng.uniform(-14, 14), rng.uniform(.80, 1.0)); save(f"{name}_{i + 1}", a, rosy(l, k))
    a, l, k = petal(240, 35); a = blur(np.pad(a, 40), 13)
    save("petal_blur", a, (1, .72, .82), True)
    n = 1100; y, x = grid(n); r = np.hypot(x, y); R = 205  # the moon with its halo
    m = noise(np.random.default_rng(8), n, n, 9, 5); disc = np.clip((R - r) / 2.5, 0, 1); shade = np.clip(1.02 - .30 * np.clip((m - .42) * 3.4, 0, 1) - .10 * (r / R) ** 3, 0, 1)
    halo = (np.exp(-np.maximum(0, r - R) / 85) * .20 + np.exp(-np.maximum(0, r - R) / 26) * .16) * np.clip((n / 2 - r) / 160, 0, 1)
    save("moon", np.maximum(disc * .92, halo), np.where(disc[..., None] > 0, np.array([1, .95, .88]) * (shade * disc + 1 - disc)[..., None], np.array([.95, .78, .84])), True)
    # A branch in bloom, reaching in from the upper left
    Q = 2; W, H = 2500, 1500; wood = Image.new("L", (W * Q, H * Q), 0); shine = Image.new("L", (W * Q, H * Q), 0); g, gs = ImageDraw.Draw(wood), ImageDraw.Draw(shine); buds = []
    def grow(x, y, angle, thick, length, depth):
        steps = int(length / 16); way = 1
        for s in range(steps):
            angle += rng.normal(0, .07) + (.10 - angle) * .02; nx, ny = x + 16 * math.cos(angle), y + 16 * math.sin(angle); t = thick * (1 - .62 * s / steps)
            g.line([(x * Q, y * Q), (nx * Q, ny * Q)], fill=255, width=max(2, int(t * Q))); g.ellipse(((nx - t / 2) * Q, (ny - t / 2) * Q, (nx + t / 2) * Q, (ny + t / 2) * Q), fill=255)
            if t > 5: gs.line([(x * Q, (y - t * .30) * Q), (nx * Q, (ny - t * .30) * Q)], fill=150, width=max(1, int(t * .20 * Q)))
            x, y = nx, ny
            if depth and s % (11 if depth == 2 else 9) == 6: way = -way; grow(x, y, angle + way * rng.uniform(.40, .80), t * .58, min(560, length * rng.uniform(.26, .44)), depth - 1)
            if s > steps * (.75 if depth == 2 else .35) and rng.random() < .16: buds.append((x, y, 2))
        buds.append((x, y, 5))
    grow(-30, 150, .14, 44, 2000, 2); grow(-30, 330, .34, 24, 1000, 2)
    wood = np.asarray(wood.resize((W, H), Image.LANCZOS), np.float32) / 255; shine = np.asarray(shine.resize((W, H), Image.LANCZOS), np.float32) / 255
    bark = noise(rng, W, H, 60, 3) * .5 + .5
    rgb = (np.array([.115, .070, .075]) * bark[..., None] + np.array([.26, .19, .21]) * (shine * bark)[..., None]); alpha = wood.copy()
    flowers = []
    for f in range(12):  # seen from the front or a little from the side
        n = 164; c = np.zeros((n, n, 3)); a = np.zeros((n, n)); squeeze, lean = rng.uniform(.62, 1), rng.uniform(0, math.pi)
        for p in rng.permutation(5):
            t = p * 72 + f * 17; pa, pl, pk = petal(74, t, rng.uniform(1.12, 1.30)); ox, oy = math.sin(math.radians(t)) * 31, -math.cos(math.radians(t)) * 31
            at = (int(45 + oy), int(45 + ox)); area = (slice(at[0], at[0] + 74), slice(at[1], at[1] + 74)); edge = blur(np.pad(pa, 4), 2.2)[4:-4, 4:-4]
            c[area] = c[area] * (1 - .22 * edge[..., None]); c[area] = c[area] * (1 - pa[..., None]) + rosy(pl, pk) * pa[..., None]; a[area] = np.maximum(a[area], pa)
        y, x = grid(n); r = np.hypot(x, y); mid = np.exp(-(r / 9) ** 2)[..., None]; c = c * (1 - mid) + np.array([.80, .22, .40]) * mid
        for s in range(15):
            q = s * .419 + rng.uniform(-.1, .1); l = rng.uniform(13, 24); d = np.exp(-(np.hypot(x - l * math.cos(q), y - l * math.sin(q)) / 2.0) ** 2)[..., None]; c = c * (1 - d) + np.array([1, .86, .45]) * d
        im = Image.fromarray((np.dstack([c, a]) * 255).clip(0, 255).astype(np.uint8), "RGBA").rotate(math.degrees(lean), Image.BICUBIC).resize((n, int(n * squeeze)), Image.LANCZOS).rotate(-math.degrees(lean), Image.BICUBIC, expand=True); flowers.append(im)
    canvas = Image.fromarray((np.dstack([rgb, alpha]) * 255).clip(0, 255).astype(np.uint8), "RGBA")
    every = [(x + rng.normal(0, 26), y + rng.normal(0, 24), k) for x, y, many in buds if y > 60 for k in range(many)]
    for i, (x, y, k) in enumerate(sorted(every, key=lambda e: rng.random())):
        back = i / len(every); f = flowers[int(rng.integers(12))]; size = rng.uniform(.40, .74) * (.80 + .25 * back); f = f.resize((max(8, int(f.width * size)), max(8, int(f.height * size))), Image.LANCZOS)
        dark = (.34 + .58 * back) * rng.uniform(.85, 1.05); f = Image.merge("RGBA", [c.point(lambda v: min(255, int(v * dark))) for c in f.split()[:3]] + [f.split()[3]])
        x, y = int(x - f.width / 2), int(y - f.height / 2)
        if 0 <= x < W - f.width and 0 <= y < H - f.height: canvas.alpha_composite(f, (x, y))
    px = np.asarray(canvas, np.float32) / 255
    save("branch", px[..., 3] * np.clip((W - np.arange(W)) / 60, 0, 1), px[..., :3])

def code():  # invented signs from a few strokes
    rng = np.random.default_rng(77)
    def sign(n, soft):
        S = 8; w = n * S; im = Image.new("L", (w, w), 0); g = ImageDraw.Draw(im); X = [w * v for v in (.24, .50, .76)]; Y = [w * v for v in (.16, .39, .61, .84)]; t = int(w * .085)
        def stroke(a, b, c, d): g.line([(X[a], Y[b]), (X[c], Y[d])], fill=255, width=t); [g.ellipse((X[p] - t / 2, Y[q] - t / 2, X[p] + t / 2, Y[q] + t / 2), fill=255) for p, q in ((a, b), (c, d))]
        row = int(rng.integers(0, 3)); stroke(0, row, 2, row)
        col = int(rng.integers(0, 3)); stroke(col, int(rng.integers(0, 2)), col, 3)
        for _ in range(int(rng.integers(1, 4))):
            kind = rng.integers(0, 4); a, b = int(rng.integers(0, 3)), int(rng.integers(0, 3))
            if kind == 0: stroke(min(a, 1), b, min(a, 1) + 1, b)
            elif kind == 1: stroke(a, b, a, b + 1)
            elif kind == 2: stroke(2 if a else 1, b, 1 if a else 0, b + 1)
            else: stroke(a, 3, max(0, a - 1), 3)
        return im
    for name, n, count in (("sign", 60, 20), ("sign_s", 36, 14), ("sign_w", 60, 8)):
        for i in range(count):
            a = np.asarray(sign(n, 1).resize((n, n), Image.LANCZOS), np.float32) / 255; halo = blur(np.pad(a, 12), n * .07)[12:-12, 12:-12]; t = a[..., None]
            edge = (.35, 1, .55) if name == "sign_w" else (.05, .85, .28)
            save(f"{name}_{i + 1}", np.maximum(a, halo * (.85 if name == "sign_w" else .42)), np.array(edge) * (1 - t) + np.array((.90, 1, .93) if name == "sign_w" else (.20, 1, .42)) * t)

def planet():
    Q = 2; W, H, R = 2300, 1400, 400; rng = np.random.default_rng(3)
    y, x = np.mgrid[0:H * Q, 0:W * Q].astype(np.float32); x = (x / Q - W / 2) / R; y = (y / Q - H / 2) / R
    t = math.radians(-17); a, b = x * math.cos(t) + y * math.sin(t), -x * math.sin(t) + y * math.cos(t)   # along and across the ring
    flat = .27; r = np.hypot(x, y); ring = np.hypot(a, b / flat); z = np.sqrt(np.clip(1 - r * r, 0, 1))
    tip = math.asin(flat); lat = b * math.cos(tip) - z * math.sin(tip) * -1 * -1; lat = b * math.cos(tip) + z * math.sin(tip) * -1
    lon = np.arctan2(a, z * math.cos(tip) + b * math.sin(tip))
    n1 = noise(rng, 2048, 1024, 7, 6, 4); wave = n1[np.clip(((lat + 1) / 2 * 1023).astype(int), 0, 1023), np.clip((np.abs((lon + 1.5 * math.pi) % (2 * math.pi) - math.pi) / math.pi * 2047).astype(int), 0, 2047)] - .5; wave = wave * np.clip((1 - np.abs(lat)) * 5, 0, 1)  # the same at both ends, so there is no seam
    line = np.arange(4096) / 4096; bands = sum(rng.uniform(.4, 1) * np.sin(2 * math.pi * (f * line + rng.random())) / f ** .45 for f in (2, 4, 7, 11, 17, 26)); bands = (bands - bands.min()) / (bands.max() - bands.min())
    k = bands[np.clip(((lat + 1) / 2 + wave * .045) * 4095, 0, 4095).astype(int)] * .85 + (wave + .5) * .15
    pal = np.array([[.50, .30, .20], [.78, .53, .33], [.93, .76, .54], [1, .92, .78]]); color = np.stack([np.interp(k, np.linspace(0, 1, 4), pal[:, c]) for c in range(3)], -1)
    sun = np.array([-.72, -.36, .60]); sun /= np.linalg.norm(sun); lit = np.clip(x * sun[0] + y * sun[1] + z * sun[2], 0, 1) ** .85
    texture = np.interp(np.arange(4096) / 4096, np.arange(700) / 700, np.clip(.62 + .22 * rng.normal(0, 1, 700), 0, 1)) * (.75 + .25 * np.sin(np.arange(4096) / 170))
    def ring_at(q):  # how dense the ring is at this distance
        s = (q - 1.26) / (2.30 - 1.26); d = texture[np.clip(s * 4095, 0, 4095).astype(int)] * np.interp(s, (0, .02, .18, .22, .60, .635, .645, .690, .70, .97, 1), (0, .28, .38, .92, 1, .9, .03, .03, .74, .62, 0))
        return d * (s > 0) * (s < 1), s
    # the ring's shadow on the planet: along the light back to the plane of the ring
    normal = (-math.sin(t) * math.cos(tip), math.cos(t) * math.cos(tip), math.sin(tip)); up = x * normal[0] + y * normal[1] + z * normal[2]; way = -up / (sun @ np.array(normal))
    hx, hy, hz = x + way * sun[0], y + way * sun[1], z + way * sun[2]; shadow = ring_at(np.sqrt(hx * hx + hy * hy + hz * hz))[0] * (way > 0)
    ball = np.clip((1 - r) * R * Q / 1.5 + .5, 0, 1); body = color * (lit * (1 - .62 * shadow) + .012)[..., None] * 1.12; haze = np.clip(1 - z, 0, 1)[..., None] ** 3 * lit[..., None] * .35; body = body * (1 - haze) + np.array([1, .90, .75]) * haze
    dens, s = ring_at(ring); rc = (np.array([.96, .84, .66]) * (1 - .35 * np.clip(s, 0, 1)[..., None]) + np.array([.05, .06, .09]) * np.clip(s, 0, 1)[..., None])
    # the planet's shadow on the ring: this point of the plane seen from the sun
    pz = -(x * normal[0] + y * normal[1]) / normal[2]; toward = x * sun[0] + y * sun[1] + pz * sun[2]; off = np.sqrt(np.clip(x * x + y * y + pz * pz - toward ** 2, 0, None)); dark = np.clip((1 - off) * 14, 0, 1) * (toward < 0)
    rc = rc * (1 - .97 * dark)[..., None] * .92; front = (b > 0) | (r > 1)
    ra = np.clip(dens * 1.02, 0, 1) * front
    alpha = ra + ball * (1 - ra); rgb = (rc * ra[..., None] + np.clip(body, 0, 1) * (ball * (1 - ra))[..., None])
    alpha, rgb = shrink(alpha, Q), shrink(rgb, Q); save("planet", alpha, rgb / np.maximum(alpha, 1e-4)[..., None])
    for name, n, tint in (("moon_l", 120, (.80, .78, .76)), ("moon_s", 54, (.92, .72, .52))):
        S = 4; y, x = grid(n * S); x, y = x / (n * S * .47), y / (n * S * .47); r = np.hypot(x, y); z = np.sqrt(np.clip(1 - r * r, 0, 1)); m = noise(rng, n * S, n * S, 6, 5)
        lit = np.clip(x * sun[0] + y * sun[1] + z * sun[2], 0, 1) ** .8 * (.65 + .6 * (m - .3)); a = np.clip((1 - r) * n * S * .47 / 3, 0, 1)
        save(name, shrink(a, S), np.clip(shrink(lit * a, S) / np.maximum(shrink(a, S), 1e-3), 0, 1)[..., None] * np.array(tint) + .01)

def lanterns():
    S = 3; w, h = 300 * S, 380 * S; y, x = np.mgrid[0:h, 0:w].astype(np.float32); x = (x - w / 2) / S; y = y / S - 60
    k = np.clip(y / 190, 0, 1); half = 62 + 16 * np.sin(math.pi * np.clip(1 - k * .86, 0, 1)) - 20 * k ** 2 - 26 * np.clip(1 - y / 34, 0, 1) ** 2   # paper, narrower at the open lower end
    a = np.clip(np.minimum(half - np.abs(x), np.minimum(y, 190 - y)) / 1.2, 0, 1); u = np.clip(np.abs(x) / np.maximum(half, 1), 0, 1)
    fire = np.exp(-((x / 58) ** 2 + ((y - 172) / 80) ** 2)); light = .40 + .30 * k + .75 * fire - .20 * u ** 3
    crease = 1 - .13 * np.exp(-((np.abs(x) - half * .52) / 1.6) ** 2) - .10 * np.exp(-(x / 1.5) ** 2) - .25 * np.exp(-((y - 187) / 2.2) ** 2)
    light = np.clip(light * crease, 0, 1.4); color = np.stack([np.clip(light * 1.35, 0, 1), np.clip(light * 1.30 - .28, 0, 1) * .80, np.clip(light * 1.2 - .58, 0, 1) * .62], -1)
    halo = np.exp(-np.hypot(x / 1.0, (y - 125) / 1.15) / 46) * .62 * np.clip((150 - np.abs(x)) / 45, 0, 1) * np.clip((y + 60) / 50, 0, 1) * np.clip((320 - y) / 60, 0, 1)
    alpha = np.maximum(a, halo); rgb = color * a[..., None] + np.array([1, .45, .12]) * (1 - a[..., None])
    alpha, rgb = shrink(alpha, S), shrink(rgb * alpha[..., None], S) / np.maximum(shrink(alpha, S), 1e-4)[..., None]
    save("lantern_l", alpha, rgb)
    im = Image.open(f"{out}/lantern_l.png").convert("RGBa")
    for name, n in (("lantern_m", 120), ("lantern_s", 42)): im.resize((n, n * 380 // 300), Image.LANCZOS).convert("RGBA").save(f"{out}/{name}.png")
    h, w = 200, 90; y, x = np.mgrid[0:h, 0:w].astype(np.float32); k = y / h; wobble = 9 * np.sin(k * 21) * k + 4 * np.sin(k * 47 + 1)   # its light on the water
    broken = .45 + .55 * np.clip(np.sin(k * 62 + 3 * np.sin(k * 11)) + .35, 0, 1)
    save("glint", np.exp(-((x - w / 2 - wobble) / (5 + 14 * k)) ** 2) * np.clip(np.sin(math.pi * k), 0, 1) ** .8 * broken * .9 * np.clip(np.minimum(x, w - x) / 12, 0, 1), (1, .52, .17))
    Image.open(f"{out}/glint.png").convert("RGBa").resize((40, 89), Image.LANCZOS).convert("RGBA").save(f"{out}/glint_s.png")
    W, H = 3840, 470; X = np.arange(W); y = np.arange(H, dtype=np.float32)[:, None]; rng = np.random.default_rng(14)   # mountains on the far shore, in three depths
    rgb, alpha = np.zeros((H, W, 3), np.float32), np.zeros((H, W), np.float32)
    for low, high, rough, tone in ((200, 420, 1.0, (.034, .055, .095)), (105, 330, 1.0, (.018, .030, .055)), (26, 120, 1.3, (0, 0, 0))):
        ridge = np.zeros(W); amp = 1.0; total = 0
        for f in (3, 6, 12, 24, 48, 96, 192, 384): ridge += amp * np.interp(X / W * f + rng.random(), np.arange(f + 3), rng.random(f + 3)); total += amp; amp *= .56 * rough ** .2
        top = np.maximum(8, H - low - high * (ridge / total - .5) * 1.5); a = np.clip(y - top, 0, 1); mist = np.clip((y - top) / (H - top), 0, 1)[..., None] * .5 + .5
        rgb = rgb * (1 - a[..., None]) + np.array(tone) * mist * a[..., None]; alpha = np.maximum(alpha, a)
    save("mountains", alpha, rgb)

jobs = {"small": small, "glows": glows, "silhouettes": silhouettes, "sea": sea, "fireworks": fireworks, "blossoms": blossoms, "code": code, "planet": planet, "lanterns": lanterns, **{f"aurora{i}": (lambda i=i: aurora(i)) for i in range(4)}}
if part: jobs[part]()
else:
    import subprocess
    running = [subprocess.Popen([sys.executable, __file__, out, j]) for j in jobs]
    if any([r.wait() for r in running]): raise SystemExit("an image is missing")
