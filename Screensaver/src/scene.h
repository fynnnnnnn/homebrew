// SPDX-License-Identifier: GPL-3.0-or-later
// The moving pictures: where each small image is at a moment. No console code, so host/render.cpp can draw the same on a PC.
//
// Stars: ported from the "Starfield" screen saver of Glasshouse (https://github.com/rorygallagher2024/glasshouse),
// Copyright (c) 2026 Rory Gallagher, MIT License, through the web wallpaper "Sternenhimmel". Snow: from the web wallpaper
// "Schneefall". Sizes are in units of the interface, 1920 x 1080. It draws in 4K, so one unit is two pixels.
#pragma once
#include <cstdint>

namespace scene {
enum Theme : std::uint32_t { Clock = 0, Stars, Snow, Rain, Fireflies, Aurora, Embers, ThemeCount };
inline const char *const theme_names[ThemeCount] = {"uhr", "sterne", "schnee", "regen", "gluehwuermchen", "polarlicht", "glut"}; // as in the settings file

// Files made by tools/images.py
enum Image : std::uint8_t { StarSBlue, StarSWhite, StarSWarm, StarMBlue, StarMWhite, StarMWarm, StarLBlue, StarLWhite, StarLWarm, Meteor, FlakeS, FlakeM, FlakeL, FlakeBlur,
                            Crystal1, Crystal2, Crystal3, Crystal4, Crystal5, Crystal6, CrystalS1, CrystalS2, CrystalS3, CrystalS4, CrystalS5, CrystalS6, DropFar, DropNear, Ripple, LightAmber, LightRed, LightBlue, LightTeal, GlowNight, Meadow,
                            Firefly, FireflyFar, GlowGreen, Forest, Aurora1, Aurora2, Aurora3, Aurora4, GlowFire, EmberS, EmberM, EmberRed, EmberBlur, ImageCount };
inline const char *const image_names[ImageCount] = {"star_s_blue", "star_s_white", "star_s_warm", "star_m_blue", "star_m_white", "star_m_warm", "star_l_blue", "star_l_white", "star_l_warm", "meteor",
                                                    "flake_s", "flake_m", "flake_l", "flake_blur", "crystal_1", "crystal_2", "crystal_3", "crystal_4", "crystal_5", "crystal_6", "crystal_s_1", "crystal_s_2", "crystal_s_3", "crystal_s_4", "crystal_s_5", "crystal_s_6", "drop_far", "drop_near",
                                                    "ripple", "light_amber", "light_red", "light_blue", "light_teal", "glow_night", "meadow", "firefly", "firefly_far", "glow_green", "forest",
                                                    "aurora_1", "aurora_2", "aurora_3", "aurora_4", "glow_fire", "ember_s", "ember_m", "ember_red", "ember_blur"};
inline bool image_used(unsigned i, Theme t) {
    switch (t) {
    case Stars: return i <= Meteor;
    case Snow: return i >= FlakeS && i <= CrystalS6;
    case Rain: return i >= DropFar && i <= LightTeal;
    case Fireflies: return (i >= GlowNight && i <= FireflyFar) || i <= StarMWarm;
    case Aurora: return (i >= GlowGreen && i <= Aurora4) || i <= StarMWarm;
    case Embers: return i >= GlowFire;
    default: return false;
    }
}

inline float sine(float x) { // no library needed; good to about 0.001
    constexpr float pi = 3.14159265f;
    x -= 2 * pi * float(int(x / (2 * pi)));
    if (x > pi) x -= 2 * pi;
    if (x < -pi) x += 2 * pi;
    const float y = 1.27323954f * x - 0.405284735f * x * (x < 0 ? -x : x);
    return 0.225f * (y * (y < 0 ? -y : y) - y) + y;
}
inline float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

struct Sprite {
    std::uint8_t image, kind;
    std::uint8_t every;                           // so slow that it is enough to move it with each n-th picture
    bool resizes;
    float x, y, w, h, alpha;                      // what is drawn: top left corner, size, visibility
    float px, py, vx, vy, age, life, base, phase, rate, reach; // how it moves
};
constexpr int kMost = 1360;

class Scene {
public:
    Sprite s[kMost];
    int count = 0;
    void start(Theme t, float width, float height, std::uint32_t seed) {
        theme = t; W = width; H = height; u = height / 1080; random = seed | 1; count = 0; time = 0; next = 3.5f;
        switch (t) {
        case Stars: stars(967, 282, 51); add(Meteor, Shot).alpha = 0; break;
        case Snow:
            for (int i = 0; i < 540; i++) flake(add(FlakeS, Far, 2), true);
            for (int i = 0; i < 288; i++) flake(add(FlakeM, Middle), true);
            for (int i = 0; i < 72; i++) flake(add(FlakeL, Near), true);
            for (int i = 0; i < 12; i++) flake(add(FlakeBlur, Blurred), true);
            break;
        case Rain:
            for (int i = 0; i < 34; i++) light(add(Image(LightAmber + (i % 5 < 2 ? 0 : i % 5 - 1)), Lamp, 2), true);
            for (int i = 0; i < 90; i++) ripple(add(Ripple, Ring), true);
            for (int i = 0; i < 230; i++) drop(add(DropFar, Far), true);
            for (int i = 0; i < 90; i++) drop(add(DropNear, Near), true);
            break;
        case Fireflies:
            stars(150, 24, 0);
            back(GlowNight, 0.5f, 1.7f, 0.66f, 1);
            for (int i = 0; i < 70; i++) firefly(add(FireflyFar, Far), true);
            for (int i = 0; i < 22; i++) firefly(add(Firefly, Near), true);
            back(Meadow, 0.5f, 1, 460.0f / 2160, 1);
            for (int i = 0; i < 12; i++) firefly(add(Firefly, Near), true); // these are in front of the grass
            break;
        case Aurora:
            stars(330, 90, 0);
            back(GlowGreen, 0.5f, 1.9f, 0.52f, 1);
            for (int i = 0; i < 7; i++) {
                Sprite &p = add(Image(Aurora1 + i % 4), Curtain);
                p.resizes = true;
                p.phase = float(i) * 1.7f; p.rate = 0.045f + 0.013f * float(i % 5);
                p.px = W * (0.06f + 0.148f * float(i)); p.py = H * (0.46f - 0.075f * float(i % 3)); p.base = i % 3 == 2 ? 0.62f : 1;
            }
            back(Forest, 0.5f, 1, 620.0f / 2160, 1);
            break;
        case Embers:
            back(GlowFire, 0.5f, 1.3f, 0.50f, 0.85f);
            for (int i = 0; i < 230; i++) ember(add(EmberS, Far), true);
            for (int i = 0; i < 170; i++) ember(add(i % 3 ? EmberM : EmberRed, Middle), true);
            for (int i = 0; i < 9; i++) ember(add(EmberBlur, Blurred), true);
            break;
        default: break;
        }
        step(0);
    }
    void step(float dt) {
        time += dt;
        // slow, layered waves make natural gusts, as in the wallpaper
        const float gust = (0.15f + 0.24f * (sine(time * 0.071f) * 0.6f + sine(time * 0.173f + 1.3f) * 0.3f + sine(time * 0.419f + 4.1f) * 0.1f)) * 120 * u;
        for (int i = 0; i < count; i++) {
            Sprite &p = s[i];
            p.age += dt;
            const float k = p.life > 0 ? p.age / p.life : 0;
            switch (p.kind) {
            case Star: {
                if (p.age >= p.life) star(p, false);
                p.px += p.vx * dt; p.py += p.vy * dt;
                const float l = p.age / p.life, twinkle = p.reach > 0 ? 1 - p.reach * (0.5f + 0.5f * sine(time * p.rate + p.phase)) : 1;
                put(p, p.px, p.py, p.w, p.h, p.base * clamp01(l * 10) * clamp01((1 - l) * 10) * twinkle);
                break; }
            case Shot: meteor(p, dt); break;
            case Back: put(p, p.px, p.py, p.w, p.h, p.base * (p.reach > 0 ? 1 - p.reach * (0.5f + 0.3f * sine(time * 0.21f) + 0.2f * sine(time * p.rate)) : 1)); break;
            case Curtain: {
                const float w = W * (0.60f + 0.07f * sine(time * p.rate * 0.7f + p.phase)), h = H * (0.60f + 0.09f * sine(time * p.rate * 1.3f + p.phase * 2));
                const float a = 0.5f + 0.5f * sine(time * p.rate * 1.9f + p.phase * 3), flicker = 0.94f + 0.06f * sine(time * 0.9f + p.phase * 7);
                put(p, p.px + W * 0.08f * sine(time * p.rate + p.phase), p.py, w, h, p.base * (0.16f + 0.84f * a * a) * flicker);
                break; }
            case Lamp:
                if (p.age >= p.life) light(p, false);
                p.px += p.vx * dt; p.py += p.vy * dt;
                put(p, p.px, p.py, p.w, p.h, p.base * clamp01(p.age / p.life * 5) * clamp01((1 - p.age / p.life) * 5) * (0.85f + 0.15f * sine(time * p.rate + p.phase)));
                break;
            case Ring:
                if (k >= 1) ripple(p, false);
                { const float l = p.age < 0 ? 0 : p.age / p.life, w = (8 + 74 * l) * u * p.base; put(p, p.px, p.py, w, w * 56 / 180, p.age < 0 ? 0 : (1 - l) * (1 - l) * 1.1f); }
                break;
            default:
                if (theme == Snow) {
                    p.py += p.vy * dt;
                    p.px += gust * p.life * dt; // life: how much the wind takes it along
                    if (p.py > H + 50 * u) flake(p, false);
                    if (p.px > W + 50 * u) p.px -= W + 100 * u;
                    if (p.px < -50 * u) p.px += W + 100 * u;
                    put(p, p.px + sine(time * p.rate + p.phase) * p.reach, p.py, p.w, p.h, p.base);
                } else if (theme == Rain) {
                    p.px += p.vx * dt; p.py += p.vy * dt;
                    if (p.py > p.reach) drop(p, false);
                    put(p, p.px, p.py, p.w, p.h, p.base);
                } else if (theme == Fireflies) {
                    if (p.age >= p.life) firefly(p, false);
                    const float l = p.age / p.life, pulse = 0.5f + 0.5f * sine(time * p.rate + p.phase);
                    p.px += (p.vx + p.reach * sine(time * 0.37f + p.phase * 3)) * dt;
                    p.py += (p.vy + p.reach * 0.8f * sine(time * 0.53f + p.phase * 5)) * dt;
                    put(p, p.px, p.py, p.w, p.w, p.base * clamp01(l * 5) * clamp01((1 - l) * 5) * (0.06f + 0.94f * pulse * pulse));
                } else {
                    if (p.age >= p.life) ember(p, false);
                    const float l = p.age / p.life;
                    p.py += p.vy * (1 - 0.4f * l) * dt;
                    p.px += (p.vx + 38 * u * sine(time * p.rate + p.phase) + 14 * u * sine(time * p.rate * 2.7f + p.phase * 2)) * dt;
                    const float size = p.reach * (1 - 0.05f * float(int(l * 9))); // in steps: a new size is expensive for the interface
                    put(p, p.px, p.py, size, size, p.base * clamp01(l * 12) * clamp01((1 - l) * 1.6f) * (p.kind == Blurred ? 1 : 0.72f + 0.28f * sine(time * 9 * p.rate + p.phase)));
                }
            }
        }
    }
private:
    enum Kind : std::uint8_t { Star, Shot, Back, Curtain, Lamp, Ring, Far, Middle, Near, Blurred };
    Theme theme = Clock;
    float W = 1920, H = 1080, u = 1, time = 0, next = 0;
    std::uint32_t random = 1;
    float rnd(float a, float b) { random = random * 1664525 + 1013904223; return a + (b - a) * float(random >> 8 & 0xffff) / 65535; }
    Sprite &add(Image i, Kind kind, int every = 1) { Sprite &p = s[count < kMost ? count++ : kMost - 1]; p = Sprite{}; p.image = i; p.kind = kind; p.every = std::uint8_t(every); return p; }
    static void put(Sprite &p, float cx, float cy, float w, float h, float a) { p.w = w; p.h = h; p.x = cx - w / 2; p.y = cy - h / 2; p.alpha = clamp01(a); }

    // Something wide at the lower edge: a glow, or what stands black in front of it. In parts of the screen
    void back(Image i, float x, float w, float h, float light) {
        Sprite &p = add(i, Back, 4);
        p.w = W * w; p.h = H * h; p.px = W * x; p.py = H - p.h / 2; p.base = light; p.rate = i == GlowFire ? 2.3f : 0.5f;
        if (i == Meadow || i == Forest) p.py += 1; else p.reach = i == GlowFire ? 0.30f : 0.45f;
    }
    // reach: how much it twinkles
    void stars(int small, int medium, int large) {
        for (int i = 0; i < small + medium + large; i++) { Sprite &p = add(StarSBlue, Star, i < small ? 6 : i < small + medium ? 3 : 2); star(p, true); }
    }
    void star(Sprite &p, bool anywhere) { // the three layers of the original: size, life, speed
        const int layer = p.every == 6 ? 0 : p.every == 3 ? 1 : 2;
        const float tint = rnd(0, 1);
        const int color = layer == 0 ? (tint < 0.55f ? 0 : tint < 0.9f ? 1 : 2) : layer == 1 ? (tint < 0.3f ? 0 : tint < 0.75f ? 1 : 2) : tint < 0.3f ? 0 : tint < 0.5f ? 1 : 2;
        p.image = std::uint8_t(StarSBlue + layer * 3 + color);
        p.life = layer == 0 ? rnd(12, 20) : layer == 1 ? rnd(11, 17) : rnd(9, 15);
        p.age = anywhere ? rnd(0, p.life) : 0;
        p.w = p.h = (layer == 0 ? rnd(2.8f, 5) : layer == 1 ? rnd(6, 9) : rnd(20, 32)) * u;
        p.base = layer == 0 ? rnd(0.35f, 0.85f) : layer == 1 ? rnd(0.65f, 1) : rnd(0.8f, 1);
        p.reach = layer == 0 ? 0 : layer == 1 ? rnd(0, 0.25f) : rnd(0.1f, 0.45f); p.rate = rnd(1.2f, 4); p.phase = rnd(0, 6.28f);
        const float angle = (210 + rnd(-8, 8)) * 0.0174533f, speed = (layer == 0 ? 1.5f : layer == 1 ? 3.0f : 5.5f) * u;
        p.vx = sine(angle + 1.5707963f) * speed; p.vy = sine(angle) * speed;
        p.px = rnd(0, W + 60 * u); p.py = rnd(0, H + 40 * u);
    }
    void meteor(Sprite &p, float dt) { // the image has the tail in it: 38 degrees, head at the lower right
        const float w = 600 * u, h = 480 * u, head_x = 1160.0f / 1200, head_y = 920.0f / 960;
        if (next > 0) {
            next -= dt;
            p.alpha = 0;
            if (next > 0) return;
            const float tx = rnd(W * 0.25f, W * 0.85f), ty = rnd(H * 0.25f, H * 0.85f), back = (tx / 0.788f < ty / 0.616f ? tx / 0.788f : ty / 0.616f) + 60 * u;
            p.px = tx - 0.788f * back; p.py = ty - 0.616f * back; p.age = 0;
        }
        p.px += 0.788f * 1900 * u * dt; p.py += 0.616f * 1900 * u * dt;
        p.w = w; p.h = h; p.x = p.px - w * head_x; p.y = p.py - h * head_y;
        p.alpha = clamp01(p.age * 10);
        if (p.x > W || p.y > H) next = 15 * rnd(0.7f, 1.3f);
    }
    void flake(Sprite &p, bool anywhere) { // sizes and speeds of the wallpaper; the blurred ones are close to the eye
        const int k = p.kind;
        float size = k == Far ? rnd(1.8f, 3) : k == Middle ? rnd(3.5f, 6) : k == Near ? rnd(9, 17) : rnd(38, 72);
        const bool crystal = k == Near ? rnd(0, 1) < 0.45f : k == Middle && size > 5.2f;
        p.image = std::uint8_t(crystal ? (k == Near ? Crystal1 : CrystalS1) + int(rnd(0, 5.99f)) : k == Far ? FlakeS : k == Middle ? FlakeM : k == Near ? FlakeL : FlakeBlur);
        if (crystal) size *= k == Near ? 2.1f : 1.6f; else if (k != Blurred) size *= 1.5f; // the images have a soft edge
        p.w = p.h = size * u;
        p.base = k == Far ? rnd(0.30f, 0.60f) : k == Middle ? rnd(0.55f, 0.90f) : k == Near ? rnd(0.55f, 0.90f) : rnd(0.05f, 0.13f);
        p.vy = (k == Far ? rnd(22, 38) : k == Middle ? rnd(45, 75) : k == Near ? rnd(95, 150) : rnd(170, 230)) * u;
        p.life = k == Far ? 0.5f : k == Middle ? 0.8f : k == Near ? 1.0f : 1.4f; p.age = 0;
        p.phase = rnd(0, 6.28f); p.rate = rnd(0.4f, 1.1f); p.reach = (k == Far ? 6 : k == Middle ? 12 : 22) * rnd(0.6f, 1.3f) * u;
        p.px = rnd(-40, 1) * u + rnd(0, W + 40 * u);
        p.py = anywhere ? rnd(-40 * u, H + 40 * u) : -rnd(40, 100) * u;
    }
    void light(Sprite &p, bool anywhere) { // lamps far behind the rain, out of focus
        p.life = rnd(16, 34); p.age = anywhere ? rnd(0, p.life) : 0;
        p.w = p.h = rnd(46, 150) * u; p.base = rnd(0.06f, 0.20f);
        p.px = rnd(-0.02f, 1.02f) * W; p.py = H * (0.62f - 0.40f * rnd(0, 1) * rnd(0, 1) + 0.10f * rnd(-1, 1));
        p.vx = rnd(-5, 5) * u; p.vy = rnd(-1, 1) * u; p.phase = rnd(0, 6.28f); p.rate = rnd(0.3f, 1.6f);
    }
    void drop(Sprite &p, bool anywhere) {
        const bool near = p.kind == Near;
        const float speed = (near ? rnd(1350, 1750) : rnd(850, 1150)) * u;
        p.vy = speed; p.vx = -speed * 0.13f;
        p.h = (near ? rnd(100, 150) : rnd(48, 80)) * u; p.w = p.h * (near ? 44.0f / 280 : 24.0f / 150);
        p.base = near ? rnd(0.35f, 0.70f) : rnd(0.16f, 0.40f);
        p.reach = H * rnd(near ? 0.90f : 0.78f, near ? 1.08f : 0.95f);
        p.px = rnd(0, W * 1.16f);
        p.py = anywhere ? rnd(-H * 0.2f, p.reach) : -rnd(60, 400) * u;
    }
    void ripple(Sprite &p, bool anywhere) {
        p.resizes = true;
        p.life = rnd(0.5f, 1); p.age = anywhere ? -rnd(0, 1.5f) : -rnd(0, 0.5f);
        p.py = H * rnd(0.79f, 0.995f); p.px = rnd(0, W); p.base = 0.35f + 1.05f * (p.py / H - 0.79f) / 0.20f;
    }
    void firefly(Sprite &p, bool anywhere) { // reach: how far it wanders
        const bool near = p.kind == Near;
        p.life = rnd(9, 20); p.age = anywhere ? rnd(0, p.life) : 0;
        p.w = p.h = (near ? rnd(44, 96) : rnd(9, 20)) * u; p.base = near ? rnd(0.7f, 1) : rnd(0.45f, 0.95f);
        p.px = rnd(0, W); p.py = near ? rnd(H * 0.30f, H * 0.97f) : rnd(H * 0.52f, H * 0.90f);
        p.vx = (near ? rnd(-22, 22) : rnd(-7, 7)) * u; p.vy = (near ? rnd(-14, 8) : rnd(-4, 3)) * u; p.reach = (near ? 28 : 9) * u;
        p.phase = rnd(0, 6.28f); p.rate = rnd(0.7f, 1.9f);
    }
    void ember(Sprite &p, bool anywhere) { // reach: its size at the start
        const int k = p.kind;
        p.resizes = true;
        p.life = k == Far ? rnd(6, 14) : k == Middle ? rnd(5, 12) : rnd(5, 9); p.age = anywhere ? rnd(0, p.life) : 0;
        p.reach = (k == Far ? rnd(6, 11) : k == Middle ? rnd(14, 34) : rnd(30, 68)) * u; p.base = k == Far ? rnd(0.5f, 1) : k == Middle ? rnd(0.75f, 1) : rnd(0.08f, 0.20f);
        p.vy = -(k == Far ? rnd(35, 95) : k == Middle ? rnd(60, 160) : rnd(120, 210)) * u; p.vx = rnd(-14, 14) * u;
        p.phase = rnd(0, 6.28f); p.rate = rnd(0.4f, 1.3f);
        p.px = rnd(0, W); p.py = H + 20 * u + (anywhere ? p.vy * 0.82f * p.age : 0);
    }
};
}
