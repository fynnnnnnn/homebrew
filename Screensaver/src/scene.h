// SPDX-License-Identifier: GPL-3.0-or-later
// The moving pictures: where each small image is at a moment. No console code, so host/render.cpp can draw the same on a PC.
//
// Stars: ported from the "Starfield" screen saver of Glasshouse (https://github.com/rorygallagher2024/glasshouse),
// Copyright (c) 2026 Rory Gallagher, MIT License, through the web wallpaper "Sternenhimmel". Snow: from the web wallpaper
// "Schneefall". Sizes are in units of the interface, 1920 x 1080. It draws in 4K, so one unit is two pixels.
#pragma once
#include <cstdint>

namespace scene {
enum Theme : std::uint32_t { Clock = 0, Stars, Snow, Rain, Fireflies, Aurora, Embers, DeepSea, Fireworks, Blossoms, Code, Planet, Lanterns, ThemeCount, Own = 99 }; // Own: made by the user, see below
inline const char *const theme_names[ThemeCount] = {"clock", "stars", "snow", "rain", "fireflies", "aurora", "embers", "deep_sea", "fireworks", "blossoms", "code", "planet", "lanterns"}; // as in the settings file

// Files made by tools/images.py
enum Image : std::uint8_t { StarSBlue, StarSWhite, StarSWarm, StarMBlue, StarMWhite, StarMWarm, StarLBlue, StarLWhite, StarLWarm, Meteor, FlakeS, FlakeM, FlakeL, FlakeBlur,
                            Crystal1, Crystal2, Crystal3, Crystal4, Crystal5, Crystal6, CrystalS1, CrystalS2, CrystalS3, CrystalS4, CrystalS5, CrystalS6, DropFar, DropNear, Ripple, LightAmber, LightRed, LightBlue, LightTeal, GlowNight, Meadow,
                            Firefly, FireflyFar, GlowGreen, Forest, Aurora1, Aurora2, Aurora3, Aurora4, GlowFire, EmberS, EmberM, EmberRed, EmberBlur,
                            GlowSea, Rays1, Rays2, Plankton, Jelly1, Jelly2, JellyM1, JellyM2, JellyS1, JellyS2,
                            GlowCity, Skyline, GlowFlash, Burst1, Burst5 = Burst1 + 4, SparkLGold, SparkLRed, SparkLBlue, SparkLGreen, SparkLViolet, SparkSGold, SparkSRed, SparkSBlue, SparkSGreen, SparkSViolet,
                            Moon, Branch, Petal1, Petal6 = Petal1 + 5, PetalS1, PetalS6 = PetalS1 + 5, PetalBlur,
                            Sign1, Sign20 = Sign1 + 19, SignS1, SignS14 = SignS1 + 13, SignW1, SignW8 = SignW1 + 7,
                            Planet1, MoonL, MoonS, Mountains, LanternS, LanternM, LanternL, Glint, GlintS, ImageCount };
inline const char *const image_names[ImageCount] = {"star_s_blue", "star_s_white", "star_s_warm", "star_m_blue", "star_m_white", "star_m_warm", "star_l_blue", "star_l_white", "star_l_warm", "meteor",
                                                    "flake_s", "flake_m", "flake_l", "flake_blur", "crystal_1", "crystal_2", "crystal_3", "crystal_4", "crystal_5", "crystal_6", "crystal_s_1", "crystal_s_2", "crystal_s_3", "crystal_s_4", "crystal_s_5", "crystal_s_6", "drop_far", "drop_near",
                                                    "ripple", "light_amber", "light_red", "light_blue", "light_teal", "glow_night", "meadow", "firefly", "firefly_far", "glow_green", "forest",
                                                    "aurora_1", "aurora_2", "aurora_3", "aurora_4", "glow_fire", "ember_s", "ember_m", "ember_red", "ember_blur",
                                                    "glow_sea", "glow_rays_1", "glow_rays_2", "plankton", "jelly_1", "jelly_2", "jelly_m_1", "jelly_m_2", "jelly_s_1", "jelly_s_2",
                                                    "glow_city", "skyline", "glow_flash", "burst_1", "burst_2", "burst_3", "burst_4", "burst_5", "spark_l_gold", "spark_l_red", "spark_l_blue", "spark_l_green", "spark_l_violet", "spark_s_gold", "spark_s_red", "spark_s_blue", "spark_s_green", "spark_s_violet",
                                                    "moon", "branch", "petal_1", "petal_2", "petal_3", "petal_4", "petal_5", "petal_6", "petal_s_1", "petal_s_2", "petal_s_3", "petal_s_4", "petal_s_5", "petal_s_6", "petal_blur",
                                                    "sign_1", "sign_2", "sign_3", "sign_4", "sign_5", "sign_6", "sign_7", "sign_8", "sign_9", "sign_10", "sign_11", "sign_12", "sign_13", "sign_14", "sign_15", "sign_16", "sign_17", "sign_18", "sign_19", "sign_20",
                                                    "sign_s_1", "sign_s_2", "sign_s_3", "sign_s_4", "sign_s_5", "sign_s_6", "sign_s_7", "sign_s_8", "sign_s_9", "sign_s_10", "sign_s_11", "sign_s_12", "sign_s_13", "sign_s_14", "sign_w_1", "sign_w_2", "sign_w_3", "sign_w_4", "sign_w_5", "sign_w_6", "sign_w_7", "sign_w_8",
                                                    "planet", "moon_l", "moon_s", "mountains", "lantern_s", "lantern_m", "lantern_l", "glint", "glint_s"};
inline bool image_used(unsigned i, Theme t) {
    switch (t) {
    case Stars: return i <= Meteor;
    case Snow: return i >= FlakeS && i <= CrystalS6;
    case Rain: return i >= DropFar && i <= LightTeal;
    case Fireflies: return (i >= GlowNight && i <= FireflyFar) || i <= StarMWarm;
    case Aurora: return (i >= GlowGreen && i <= Aurora4) || i <= StarMWarm;
    case Embers: return i >= GlowFire && i <= EmberBlur;
    case DeepSea: return i >= GlowSea && i <= JellyS2;
    case Fireworks: return (i >= GlowCity && i <= SparkSViolet) || i <= StarMWarm;
    case Blossoms: return (i >= Moon && i <= PetalBlur) || i <= StarMWarm;
    case Code: return i >= Sign1 && i <= SignW8;
    case Planet: return (i >= Planet1 && i <= MoonS) || i <= Meteor;
    case Lanterns: return (i >= Mountains && i <= GlintS) || i == GlowNight || i <= StarMWarm;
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
inline float cosine(float x) { return sine(x + 1.5707963f); }
inline float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
inline float fading(float x) { return 1 / (1 + x * (1 + x * (0.5f + x * (0.1667f + x * 0.0417f)))); } // close to exp(-x) for x >= 0

// A theme of the user, as the payload has read and checked it (src/own.cpp). The helper gets it as a file. Numbers in units
constexpr int kOwnPictures = 40, kOwnLayers = 4, kOwnVersions = 3;
struct OwnLayer {
    std::uint32_t versions;                        // the same image in up to three sizes, largest first: there are no mipmaps
    float widths[kOwnVersions], shape;             // height / width
    std::uint32_t count;
    float size[2], speed[2], light[2], life[2];    // from, to; life 0: crosses the whole screen
    float direction, sway, twinkle;                // degrees, 0 is to the right and 90 down; units; 0 to 1
};
struct OwnTheme {
    std::uint32_t mark, id, pictures, zoom, effect, layers;
    float seconds, light;
    float place[kOwnPictures][2];                  // width and height on the screen, 1 is all of it
    OwnLayer layer[kOwnLayers];
};
constexpr std::uint32_t kOwnMark = 0x314e574f + sizeof(OwnTheme) * 65536;
// Their images follow after ours: first the pictures, then the versions of each layer
constexpr int kOwnFirst = ImageCount, kOwnImages = kOwnPictures + kOwnLayers * kOwnVersions;
static_assert(kOwnFirst + kOwnImages <= 256);
inline bool usable(const OwnTheme &o) {
    const auto in = [](float v, float a, float b) { return v >= a && v <= b; }; // false for "not a number" as well
    if (o.mark != kOwnMark || o.pictures > kOwnPictures || o.layers > kOwnLayers || o.effect >= ThemeCount || !in(o.seconds, 3, 3600) || !in(o.light, 0, 1)) return false;
    for (unsigned i = 0; i < o.pictures; i++) if (!in(o.place[i][0], 0.01f, 1) || !in(o.place[i][1], 0.01f, 1)) return false;
    for (unsigned i = 0; i < o.layers; i++) {
        const OwnLayer &l = o.layer[i];
        if (!l.versions || l.versions > kOwnVersions || l.count > 400 || !in(l.shape, 0.02f, 50) || !in(l.direction, -360, 360) || !in(l.sway, 0, 500) || !in(l.twinkle, 0, 1)) return false;
        for (unsigned v = 0; v < l.versions; v++) if (!in(l.widths[v], 0.5f, 2000)) return false;
        for (int k = 0; k < 2; k++) if (!in(l.size[k], 1, 1000) || !in(l.speed[k], 0, 3000) || !in(l.light[k], 0, 1) || !in(l.life[k], 0, 600)) return false;
    }
    return o.pictures || o.layers || o.effect;
}

struct Sprite {
    std::uint8_t image, kind;
    std::uint8_t every;                           // so slow that it is enough to move it with each n-th picture
    bool resizes, changes;                        // its size, its image
    float x, y, w, h, alpha;                      // what is drawn: top left corner, size, visibility
    float px, py, vx, vy, age, life, base, phase, rate, reach; // how it moves
};
constexpr int kMost = 1400;

class Scene {
public:
    Sprite s[kMost];
    int count = 0;
    void start(Theme t, float width, float height, std::uint32_t seed, const OwnTheme *o = nullptr) {
        W = width; H = height; u = height / 1080; random = seed | 1; count = 0; time = 0; next = 3.5f; own = t == Own ? o : nullptr;
        if (own) pictures();
        theme = own ? Theme(own->effect) : t; // the movement of a built-in theme in front of the pictures
        fill();
        if (own) for (unsigned l = 0; l < own->layers; l++) for (unsigned i = 0; i < own->layer[l].count && count < kMost; i++) { Sprite &p = add(Image(0), Particle); p.rate = float(l); particle(p, true); }
        step(0);
    }
    void step(float dt) {
        time += dt;
        // slow, layered waves make natural gusts, as in the wallpaper
        const float gust = (0.15f + 0.24f * (sine(time * 0.071f) * 0.6f + sine(time * 0.173f + 1.3f) * 0.3f + sine(time * 0.419f + 4.1f) * 0.1f)) * 120 * u;
        if (theme == Fireworks) for (int b = 0; b < kBursts; b++) {
            Burst &q = bursts[b];
            const float t = time - q.at - q.rise;
            if (t >= 0 && !q.open) { q.open = true; burst(b); }
            if (t > q.life) launch(q);
        }
        if (theme == Code) for (Stream &q : streams) { q.head += q.speed * dt; if (int(q.head) - q.length > int(H / u / (q.near ? 33 : 20))) stream(q, false); }
        for (int i = 0; i < count; i++) {
            Sprite &p = s[i];
            p.age += dt;
            const float k = p.life > 0 ? p.age / p.life : 0;
            switch (p.kind) {
            case Star: {
                if (p.age >= p.life) star(p, false);
                p.px += p.vx * dt; p.py += p.vy * dt;
                const float l = p.age / p.life, twinkle = p.reach > 0 ? 1 - p.reach * (0.5f + 0.5f * sine(time * p.rate + p.phase)) : 1;
                put(p, p.px, p.py, p.w, p.h, theme == Lanterns && p.py > H * kShore ? 0 : p.base * clamp01(l * 10) * clamp01((1 - l) * 10) * twinkle);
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
            case Flash: {
                const Burst &q = bursts[int(p.reach)];
                const float t = time - q.at - q.rise, l = 1 - t * 1.7f;
                put(p, q.x, q.y, p.w, p.h, t < 0 || l < 0 ? 0 : l * l * clamp01(t * 25) * 0.55f);
                break; }
            case Streaks: { // drawn as a whole, it opens with the sparks
                const Burst &q = bursts[int(p.reach)];
                const float t = time - q.at - q.rise, l = t / q.life, d = 2 * q.power * u * (1 - fading(1.7f * t)) / 1.7f * 1.08f;
                put(p, q.x, q.y + q.fall * t * t * u, d < 8 ? 8 : d, d < 8 ? 8 : d, t < 0 || l > 1 || q.ring ? 0 : clamp01(t * 12) * clamp01(1.15f - l * 1.9f));
                break; }
            case Rocket: { // life: how far behind the head this part of the trail is
                const Burst &q = bursts[int(p.reach)];
                const float l = (time - q.at - p.life) / q.rise, e = 1 - l, up = 1 - e * e;
                put(p, q.from + (q.x - q.from) * up, H * 0.90f + (q.y - H * 0.90f) * up, p.w, p.h, l < 0 || l > 1 ? 0 : p.base * clamp01(e * 4) * clamp01(l * 8) * 0.8f);
                break; }
            case Spark: {
                const Burst &q = bursts[int(p.reach)];
                const float t = time - q.at - q.rise - p.life, l = t / q.life;
                if (!q.open || t < 0 || l > 1) { p.alpha = 0; break; }
                const float way = (1 - fading(1.7f * t)) / 1.7f, rest = clamp01((1 - l) * 1.7f);
                const float glitter = l < 0.45f ? 1 : 1 - clamp01((l - 0.45f) * 3) * (0.45f + 0.45f * sine(time * p.rate + p.phase));
                put(p, q.x + p.vx * way, q.y + p.vy * way + q.fall * t * t * u, p.w, p.h, p.base * rest * (0.4f + 0.6f * rest) * glitter);
                break; }
            case Sway: put(p, p.px + p.reach * (sine(time * p.rate) + 0.4f * sine(time * p.rate * 2.3f + 1)), p.py + p.reach * 0.6f * sine(time * p.rate * 1.3f + 2), p.w, p.h, p.base); break;
            case Sign: { // a stream lights up one place after the other; the signs themselves stay where they are
                const Stream &q = streams[int(p.reach)];
                const int head = int(q.head + 64) - 64, step = p.phase < 0 ? 0 : (((head - int(p.phase)) % q.length) + q.length) % q.length;
                const float cw = (q.near ? 30 : 19) * u, ch = (q.near ? 33 : 20) * u, behind = q.head - float(head) + float(step), l = 1 - behind / float(q.length);
                float a = p.phase < 0 ? 1 : step || !q.near ? l * (0.35f + 0.65f * l) * (0.86f + 0.14f * sine(time * p.rate + p.phase)) : 0;
                if (!q.near) a *= 0.55f;
                put(p, (float(q.column) + 0.5f) * cw, (float(head - step) + 0.5f) * ch, p.w, p.h, a);
                break; }
            case Mirror: { // the light of a lantern on the water. reach: which one
                const Sprite &q = s[int(p.reach)];
                const float shore = H * kShore, up = shore - (q.y + q.h), w = q.w * (q.kind == Far ? 1.0f : 0.7f), h = w * 2.4f;
                put(p, q.x + q.w / 2 + 1.5f * u * sine(time * p.rate + p.phase), shore + 3 * u + (up > 0 ? up : 0) * 0.16f + h / 2, w, h, q.alpha * 0.62f * clamp01(1.05f - up / shore) * (0.70f + 0.30f * sine(time * p.rate * 1.7f + p.phase)));
                break; }
            case Slide: slide(p, i); break;
            case Particle: particle_step(p, dt); break;
            default:
                if (theme == DeepSea) {
                    if (p.kind == Far) {
                        p.px += (p.vx + 7 * u * sine(time * 0.23f + p.phase)) * dt; p.py += (p.vy + 5 * u * sine(time * 0.31f + p.phase * 2)) * dt;
                        if (p.py < -20 * u) p.py += H + 40 * u;
                        if (p.px < -20 * u) p.px += W + 40 * u; else if (p.px > W + 20 * u) p.px -= W + 40 * u;
                        const float l = 0.5f + 0.5f * sine(time * p.rate + p.phase);
                        put(p, p.px, p.py, p.w, p.w, p.base * (0.10f + 0.90f * l * l));
                    } else if (p.kind == Blurred) {
                        const float l = 0.5f + 0.5f * sine(time * 0.17f + p.phase);
                        put(p, W * (0.5f + 0.04f * sine(time * 0.06f + p.phase)), p.h / 2 - 2, p.w, p.h, 0.25f + 0.75f * l);
                    } else { // a jellyfish: it contracts quickly, shoots up a little and opens slowly again
                        const float turn = time * p.rate + p.phase + 0.45f * sine(time * p.rate + p.phase), push = clamp01(sine(turn)), open = clamp01(-sine(turn));
                        p.py -= p.vy * (0.45f + 1.9f * push * push) * dt;
                        const float w = p.reach * (1 - 0.13f * push + 0.04f * open), h = p.reach * 1300 / 900 * (1 + 0.05f * push - 0.03f * open);
                        if (p.py < -h * 0.65f) { p.py = H + h * rnd(0.55f, 0.9f); p.px = rnd(0.06f, 0.94f) * W; }
                        put(p, p.px + p.reach * 0.10f * sine(time * 0.19f + p.phase), p.py, w, h, p.base * (0.85f + 0.15f * push));
                    }
                } else if (theme == Blossoms) {
                    const float take = p.kind == Far ? 0.5f : p.kind == Near ? 1 : 1.7f, turn = time * p.rate + p.phase;
                    p.py += p.vy * (1 + 0.35f * sine(turn * 0.7f)) * dt;
                    p.px += (gust * take + p.vx + p.reach * sine(turn)) * dt;
                    if (p.py > H + 70 * u) petal(p, false);
                    if (p.px > W + 80 * u) p.px -= W + 160 * u; else if (p.px < -80 * u) p.px += W + 160 * u;
                    const float flat = sine(turn * 1.3f + p.phase), w = p.life * (p.kind == Near ? 0.30f + 0.70f * (flat < 0 ? -flat : flat) : 1); // life: its size
                    put(p, p.px, p.py, w, p.life, p.base * (p.kind == Near ? 0.75f + 0.25f * w / p.life : 1));
                } else if (theme == Planet) { // everything circles around the planet, which wanders slowly itself
                    const float cx = W * (0.5f + 0.07f * sine(time * 0.031f + 0.5f)), cy = H * (0.5f + 0.06f * sine(time * 0.023f + 2));
                    if (p.kind == Near) { put(p, cx, cy, p.w, p.h, 1); break; }
                    const float t = time * p.rate + p.phase, a = p.reach * cosine(t), b = p.reach * 0.27f * sine(t);
                    put(p, cx + a * 0.956f + b * 0.292f, cy - a * 0.292f + b * 0.956f, p.w, p.h, (b > 0) == (p.base > 0) ? 1 : 0);
                } else if (theme == Lanterns) {
                    p.py -= p.vy * dt;
                    p.px += (p.vx + gust * 0.10f * (p.kind == Near ? 2.0f : p.kind == Middle ? 1.0f : 0.4f) + p.reach * sine(time * 0.21f + p.phase)) * dt;
                    if (p.age >= p.life || p.py < -p.h) lantern(p, false);
                    const float fire = 0.90f + 0.06f * sine(time * 5.3f * p.rate + p.phase) + 0.04f * sine(time * 13.7f * p.rate + p.phase * 3);
                    put(p, p.px, p.py, p.w, p.h, p.base * fire * clamp01(p.age * 0.4f) * clamp01((p.life - p.age) * 0.12f));
                } else if (theme == Snow) {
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
    enum Kind : std::uint8_t { Star, Shot, Back, Curtain, Lamp, Ring, Flash, Streaks, Rocket, Spark, Sway, Sign, Mirror, Slide, Particle, Far, Middle, Near, Blurred };
    static constexpr int kBursts = 5, kSparks = 72, kTrail = 3, kFarStreams = 34, kStreams = kFarStreams + 40, kFarLength = 15, kNearLength = 19;
    static constexpr float kShore = 0.80f;
    struct Burst { float x, y, from, at, rise, life, power, fall; bool open, ring; } bursts[kBursts];
    struct Stream { float head, speed; int column, length; bool near; } streams[kStreams];
    int sparks = 0;
    const OwnTheme *own = nullptr;
    Theme theme = Clock;
    float W = 1920, H = 1080, u = 1, time = 0, next = 0;
    std::uint32_t random = 1;
    float rnd(float a, float b) { random = random * 1664525 + 1013904223; return a + (b - a) * float(random >> 8 & 0xffff) / 65535; }
    Sprite &add(Image i, Kind kind, int every = 1) { Sprite &p = s[count < kMost ? count++ : kMost - 1]; p = Sprite{}; p.image = i; p.kind = kind; p.every = std::uint8_t(every); return p; }
    void fill() {
        switch (theme) {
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
        case DeepSea: {
            Sprite &g = add(GlowSea, Back, 4); g.w = W * 1.1f; g.h = H * 0.80f; g.px = W / 2; g.py = g.h / 2 - 2; g.base = 1; g.reach = 0.25f; g.rate = 0.3f;
            for (int i = 0; i < 2; i++) { Sprite &p = add(Image(Rays1 + i), Blurred, 2); p.w = W * 1.15f; p.h = H * 0.92f; p.phase = float(i) * 3.1f; }
            for (int i = 0; i < 230; i++) plankton(add(Plankton, Far, i % 3 ? 2 : 1));
            for (int i = 0; i < 13; i++) { // the small ones first, they are far away
                Sprite &p = add(Image((i < 7 ? JellyS1 : i < 11 ? JellyM1 : Jelly1) + i % 2), Near);
                p.resizes = true;
                p.reach = (i < 7 ? rnd(72, 95) : i < 11 ? rnd(165, 210) : rnd(380, 450)) * u; p.base = i < 7 ? rnd(0.35f, 0.55f) : i < 11 ? rnd(0.65f, 0.85f) : 0.95f;
                p.rate = i < 7 ? rnd(1.5f, 1.9f) : i < 11 ? rnd(1.1f, 1.4f) : rnd(0.75f, 0.9f); p.phase = rnd(0, 6.28f); p.vy = p.reach * rnd(0.10f, 0.14f);
                p.px = i < 11 ? rnd(0.04f, 0.96f) * W : W * (i == 11 ? rnd(0.18f, 0.36f) : rnd(0.62f, 0.82f)); p.py = i < 11 ? rnd(0, H * 1.2f) : H * (i == 11 ? 0.55f : 1.05f);
            }
            break; }
        case Fireworks: {
            stars(100, 12, 0);
            back(GlowCity, 0.5f, 1.5f, 0.38f, 1);
            for (int b = 0; b < kBursts; b++) { Sprite &p = add(GlowFlash, Flash); p.reach = float(b); p.w = p.h = 900 * u; }
            for (int b = 0; b < kBursts; b++) { Sprite &p = add(Image(Burst1 + b), Streaks); p.reach = float(b); p.resizes = true; }
            for (int b = 0; b < kBursts; b++) for (int i = 0; i < 14; i++) { Sprite &p = add(SparkSGold, Rocket); p.reach = float(b); p.life = float(i) * 0.016f; p.base = 1 - float(i) / 14; p.w = p.h = (9 - 0.3f * float(i)) * u; }
            sparks = count;
            for (int b = 0; b < kBursts; b++) for (int i = 0; i < kSparks * kTrail; i++) {
                static constexpr int colors[kBursts][2] = {{0, 0}, {1, 0}, {2, 4}, {3, 0}, {4, 2}}; // outside, inside: gold, red, blue, green, violet
                const int k = i % kTrail, color = colors[b][i / kTrail % 3 == 2];
                Sprite &p = add(Image((k ? SparkSGold : SparkLGold) + color), Spark);
                p.reach = float(b); p.life = float(k) * 0.05f; p.base = k ? 0.80f - 0.25f * float(k) : 1; p.w = p.h = (k ? 9 - float(k) : 22) * u; p.phase = rnd(0, 6.28f); p.rate = rnd(14, 26);
            }
            for (int b = 0; b < kBursts; b++) { launch(bursts[b]); bursts[b].at = 0.4f + 0.75f * float(b); }
            back(Skyline, 0.5f, 1, 460.0f / 2160, 1);
            break; }
        case Blossoms: {
            stars(130, 18, 0);
            Sprite &m = add(Moon, Back, 4); m.w = m.h = 550 * u; m.px = W * 0.77f; m.py = H * 0.32f; m.base = 0.92f;
            for (int i = 0; i < 90; i++) petal(add(Image(PetalS1 + i % 6), Far), true);
            Sprite &b = add(Branch, Sway); b.w = 1250 * u; b.h = 750 * u; b.px = 616 * u; b.py = 366 * u; b.base = 1; b.reach = 5 * u; b.rate = 0.55f;
            for (int i = 0; i < 64; i++) petal(add(Image(Petal1 + i % 6), Near), true);
            for (int i = 0; i < 7; i++) petal(add(PetalBlur, Blurred), true);
            break; }
        case Code:
            for (int i = 0; i < kStreams; i++) {
                Stream &q = streams[i];
                q.near = i >= kFarStreams; q.length = q.near ? kNearLength : kFarLength;
                stream(q, true);
                for (int k = 0; k < q.length; k++) { Sprite &p = add(q.near ? Image(Sign1 + int(rnd(0, 19.99f))) : Image(SignS1 + int(rnd(0, 13.99f))), Sign); p.reach = float(i); p.phase = float(k); p.w = p.h = (q.near ? 30 : 18) * u; p.rate = rnd(1.5f, 6); }
                if (q.near) { Sprite &p = add(Image(SignW1 + int(rnd(0, 7.99f))), Sign); p.reach = float(i); p.phase = -1; p.w = p.h = 30 * u; }
            }
            break;
        case Planet:
            stars(720, 170, 26); add(Meteor, Shot).alpha = 0;
            for (int i = 0; i < 5; i++) { // each moon twice, behind and in front
                const int k = i < 2 ? i : i - 3;
                Sprite &p = add(i == 2 ? Planet1 : k ? MoonS : MoonL, i == 2 ? Near : Middle);
                p.w = (i == 2 ? 1150 : k ? 27 : 60) * u; p.h = i == 2 ? 700 * u : p.w; p.base = i > 2 ? 1 : -1; p.reach = (k ? 600 : 830) * u; p.rate = k ? 0.047f : -0.027f; p.phase = k ? 2.4f : 0.6f;
            }
            break;
        case Lanterns: {
            stars(300, 44, 0);
            Sprite &g = add(GlowNight, Back, 4); g.w = W * 1.4f; g.h = H * 0.44f; g.px = W * 0.5f; g.py = H * kShore - g.h / 2; g.base = 1; g.reach = 0.2f; g.rate = 0.5f;
            Sprite &m = add(Mountains, Back, 4); m.w = W; m.h = W * 470 / 3840; m.px = W / 2; m.py = H * kShore - m.h / 2 + 1; m.base = 1;
            const int first = count;
            for (int i = 0; i < 120; i++) lantern(add(LanternS, Far), true);
            for (int i = 0; i < 24; i++) lantern(add(LanternM, Middle), true);
            for (int i = 0; i < 144; i++) { Sprite &p = add(i < 120 ? GlintS : Glint, Mirror); p.reach = float(first + i); p.phase = rnd(0, 6.28f); p.rate = rnd(1.5f, 3.5f); }
            for (int i = 0; i < 6; i++) lantern(add(LanternL, Near), true);
            break; }
        default: break;
        }
    }
    static void put(Sprite &p, float cx, float cy, float w, float h, float a) { p.w = w; p.h = h; p.x = cx - w / 2; p.y = cy - h / 2; p.alpha = clamp01(a); }

    // Something wide at the lower edge: a glow, or what stands black in front of it. In parts of the screen
    void back(Image i, float x, float w, float h, float light) {
        Sprite &p = add(i, Back, 4);
        p.w = W * w; p.h = H * h; p.px = W * x; p.py = H - p.h / 2; p.base = light; p.rate = i == GlowFire ? 2.3f : 0.5f;
        if (i == Meadow || i == Forest || i == Skyline) p.py += 1; else p.reach = i == GlowFire ? 0.30f : 0.45f;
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
    void plankton(Sprite &p) {
        p.w = p.h = rnd(3.5f, 11.5f) * u; p.base = rnd(0.25f, 0.85f); p.px = rnd(0, W); p.py = rnd(0, H);
        p.vx = rnd(-5, 5) * u; p.vy = -p.w * rnd(0.6f, 1.6f); p.phase = rnd(0, 6.28f); p.rate = rnd(0.4f, 1.5f);
    }
    void launch(Burst &q) { // the next rocket
        q.open = false;
        q.at = time + rnd(0, 0.9f); q.rise = rnd(1.0f, 1.4f); q.life = rnd(2.4f, 3.1f);
        q.x = rnd(0.12f, 0.88f) * W; q.y = rnd(0.14f, 0.50f) * H; q.from = q.x + rnd(-0.08f, 0.08f) * W;
        q.power = rnd(480, 700); q.fall = 24;
    }
    void burst(int b) {
        Burst &q = bursts[b];
        const float kind = rnd(0, 1), turn = rnd(0, 3.14f), cs = cosine(turn), sn = sine(turn);
        const bool ring = kind < 0.16f && b, willow = !b && kind > 0.4f; // the gold one likes to hang down like a willow
        q.ring = ring;
        if (willow) { q.power *= 0.90f; q.life = 4.2f; q.fall = 34; }
        for (int i = 0; i < kSparks; i++) {
            float x, y, z, l;
            if (ring) { const float a = 6.2832f * float(i) / kSparks, e = 0.42f * sine(a); x = cosine(a) * cs - e * sn; y = cosine(a) * sn + e * cs; }
            else do { x = rnd(-1, 1); y = rnd(-1, 1); z = rnd(-1, 1); l = x * x + y * y + z * z; } while (l > 1 || l < (willow ? 0.25f : 0.80f)); // on a ball
            if (i % 3 == 2 && !willow) { x *= 0.52f; y *= 0.52f; } // a smaller one inside, in the other color
            for (int k = 0; k < kTrail; k++) { Sprite &p = s[sparks + (b * kSparks + i) * kTrail + k]; p.vx = x * q.power * u; p.vy = y * q.power * u; }
        }
    }
    void petal(Sprite &p, bool anywhere) { // life: its size. The movement is the one of a leaf, from side to side
        const int k = p.kind;
        p.resizes = k == Near;
        p.life = (k == Far ? rnd(8, 13) : k == Near ? rnd(21, 36) : rnd(75, 120)) * u; p.w = p.h = p.life;
        p.base = k == Far ? rnd(0.35f, 0.65f) : k == Near ? rnd(0.80f, 1) : rnd(0.10f, 0.22f);
        p.vy = (k == Far ? rnd(16, 28) : k == Near ? rnd(38, 66) : rnd(110, 160)) * u; p.vx = (k == Far ? rnd(4, 14) : k == Near ? rnd(10, 30) : rnd(40, 70)) * u;
        p.reach = (k == Far ? 12 : k == Near ? 42 : 60) * rnd(0.6f, 1.3f) * u; p.phase = rnd(0, 6.28f); p.rate = rnd(0.7f, 1.6f);
        p.px = rnd(0, W); p.py = anywhere ? rnd(0, H) : -rnd(40, 200) * u;
    }
    void stream(Stream &q, bool anywhere) {
        const int columns = int(W / u / (q.near ? 30 : 19)) + 1, rows = int(H / u / (q.near ? 33 : 20));
        for (int tries = 0; tries < 12; tries++) { // not on top of another one that has only just begun
            q.column = int(rnd(0, float(columns) - 0.01f));
            bool free = true;
            for (const Stream &o : streams) if (&o != &q && o.near == q.near && o.column == q.column && (anywhere || o.head < float(o.length) + 3)) free = false;
            if (free) break;
        }
        q.speed = q.near ? rnd(7, 19) : rnd(5, 12);
        q.head = anywhere ? rnd(-4, float(rows + q.length)) : -rnd(1, 9);
    }
    void lantern(Sprite &p, bool anywhere) { // the far ones leave the shore, the near ones come from this side
        const int k = p.kind;
        p.w = (k == Far ? rnd(12, 21) : k == Middle ? rnd(38, 60) : rnd(110, 150)) * u; p.h = p.w * 380 / 300; p.base = k == Far ? rnd(0.65f, 0.95f) : 1;
        p.vy = (k == Far ? rnd(5, 11) : k == Middle ? rnd(11, 19) : rnd(24, 40)) * u; p.vx = rnd(-3, 5) * u; p.reach = (k == Far ? 2 : k == Middle ? 5 : 10) * u;
        p.phase = rnd(0, 6.28f); p.rate = rnd(0.8f, 1.3f);
        const float from = k == Near ? H + p.h : H * kShore - p.h * 0.5f;
        p.life = (from + p.h) / p.vy * (k == Far ? rnd(0.55f, 1) : 1); p.age = anywhere ? rnd(0, p.life) : 0;
        p.px = rnd(0, W); p.py = from - p.vy * p.age;
    }
    // ---- a theme of the user ----
    int shown = 0;           // the picture that is there, and since when
    float shown_at = 0;
    void pictures() {
        const unsigned n = own->pictures;
        if (!n) return;
        shown = int(rnd(0, float(n) - 0.01f)); shown_at = 0;
        for (unsigned i = 0; i < (n > 1 ? 2u : 1u); i++) { Sprite &p = add(Image(kOwnFirst + (unsigned(shown) + i) % n), Slide); p.changes = n > 1; p.resizes = own->zoom; p.phase = float(i); }
    }
    // Two boxes on top of each other take turns, so there are never more than two large pictures in memory. phase: 0 the lower one
    void slide(Sprite &p, int i) {
        const int n = int(own->pictures);
        const float fade = 2;
        if (n > 1 && !i && time - shown_at >= own->seconds) { // the other one is there completely: the hidden one takes the next picture
            const int out = s[0].image == kOwnFirst + shown ? 0 : 1;
            shown = (shown + 1) % n; shown_at = time;
            s[out].age = 0; s[1 - out].age = 0; s[out].life = 1; // leaves
            s[1 - out].life = 0;
        }
        const float t = time - shown_at;
        const bool here = p.image == kOwnFirst + shown;
        float a = 1; // the lower one is simply covered, only the upper one fades
        if (n > 1) {
            if (i) a = here ? clamp01(t / fade) : time < own->seconds && shown_at == 0 ? 0 : clamp01(1 - t / fade);
            else if (!here) a = t < fade || shown_at == 0 ? 1 : 0;
            if (shown_at == 0) a = here ? 1 : 0;
            if (!here && t >= fade + 0.2f && p.life > 0) { p.image = std::uint8_t(kOwnFirst + (shown + 1) % n); p.life = 0; }
        }
        const float *size = own->place[p.image - kOwnFirst];
        float w = W * size[0], h = H * size[1], x = W / 2, y = H / 2;
        if (own->zoom) { // slowly nearer or further away, each picture a little differently
            const int k = p.image * 7 % 4;
            const float whole = n > 1 ? own->seconds + 2 * fade : 60, l = n > 1 ? clamp01((here ? t : t + own->seconds) / whole) : 0.5f - 0.5f * cosine(time * 6.2832f / whole);
            const float more = 0.10f * (k & 1 ? 1 - l : l);
            w *= 1 + more; h *= 1 + more; x += (k & 2 ? 0.4f : -0.4f) * W * more; y += (k ? 0.25f : -0.25f) * H * more;
        }
        put(p, x, y, w, h, a * own->light);
    }
    void particle(Sprite &p, bool anywhere) { // rate: which layer. phase: a number of its own for sway and twinkling
        const int l = int(p.rate);
        const OwnLayer &o = own->layer[l];
        const float w = rnd(o.size[0], o.size[1]);
        unsigned v = 0;
        while (v + 1 < o.versions && o.widths[v + 1] >= w * 0.98f) v++;
        if (anywhere) p.image = std::uint8_t(kOwnFirst + kOwnPictures + l * kOwnVersions + int(v)); else if (p.w > 0) { p.age = 0; }
        if (anywhere) { p.w = w * u; p.h = p.w * o.shape; } // the size stays, as the image was chosen for it
        const float speed = rnd(o.speed[0], o.speed[1]) * u, a = o.direction * 0.0174533f;
        p.vx = cosine(a) * speed; p.vy = sine(a) * speed; p.base = rnd(o.light[0], o.light[1]); p.phase = rnd(0, 6.28f);
        p.life = rnd(o.life[0], o.life[1]); p.age = anywhere ? rnd(0, p.life) : 0; p.reach = o.sway * rnd(0.6f, 1.3f) * u;
        p.px = rnd(-p.w, W + p.w); p.py = rnd(-p.h, H + p.h);
    }
    void particle_step(Sprite &p, float dt) {
        const OwnLayer &o = own->layer[int(p.rate)];
        if (p.life > 0 && p.age >= p.life) particle(p, false);
        p.px += p.vx * dt; p.py += p.vy * dt;
        const float mx = p.w / 2 + p.reach, my = p.h / 2 + p.reach;
        if (p.px > W + mx) p.px -= W + 2 * mx; else if (p.px < -mx) p.px += W + 2 * mx;
        if (p.py > H + my) p.py -= H + 2 * my; else if (p.py < -my) p.py += H + 2 * my;
        const float own_rate = 0.5f + 0.16f * p.phase, side = p.reach * sine(time * own_rate + p.phase), a = o.direction * 0.0174533f, l = p.life > 0 ? p.age / p.life : 0.5f;
        put(p, p.px - sine(a) * side, p.py + cosine(a) * side, p.w, p.h, p.base * clamp01(l * 5) * clamp01((1 - l) * 5) * (1 - o.twinkle * (0.5f + 0.5f * sine(time * own_rate * 3 + p.phase * 2))));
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
