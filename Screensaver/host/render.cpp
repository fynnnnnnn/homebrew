// SPDX-License-Identifier: GPL-3.0-or-later
// Draws a theme on the PC the way the console does: render <theme number> <seconds> <images folder, raw RGBA> <out.raw> [folder made by own_test build]
#include "../src/scene.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
struct Picture { int w = 0, h = 0; std::vector<unsigned char> p; };
static Picture load(const std::string &f) {
    Picture i;
    FILE *in = fopen(f.c_str(), "rb");
    if (!in) { fprintf(stderr, "missing %s\n", f.c_str()); exit(1); }
    fread(&i.w, 4, 1, in); fread(&i.h, 4, 1, in);
    i.p.resize(size_t(i.w) * i.h * 4); fread(i.p.data(), 1, i.p.size(), in); fclose(in);
    return i;
}
int main(int argc, char **a) {
    const int W = 3840, H = 2160, D = 2; // two pixels for each unit
    static scene::Scene s;
    const auto theme = scene::Theme(atoi(a[1]));
    static scene::OwnTheme own;
    if (argc > 5) { FILE *f = fopen((std::string(a[5]) + "/screensaver_own_00000001.bin").c_str(), "rb"); if (!f || fread(&own, sizeof own, 1, f) != 1 || !scene::usable(own)) return 1; fclose(f); }
    s.start(theme, W / D, H / D, 77, &own);
    for (int i = 0; i < atof(a[2]) * 60; i++) s.step(1 / 60.f);
    std::vector<Picture> images(256);
    for (int i = 0; i < s.count; i++) if (const int n = s.s[i].image - scene::kOwnFirst; n >= 0 && !images[s.s[i].image].w) images[s.s[i].image] = load(std::string(a[5]) + "/screensaver_own_00000001_" + std::to_string(n) + ".raw");
    for (int i = 0; i < scene::ImageCount; i++) if (scene::image_used(i, theme == scene::Own ? scene::Theme(own.effect) : theme)) images[i] = load(std::string(a[3]) + "/" + scene::image_names[i] + ".raw");
    std::vector<float> out(W * H * 3);
    for (int i = 0; i < s.count; i++) {
        auto p = s.s[i];
        p.x *= D; p.y *= D; p.w *= D; p.h *= D;
        const Picture &t = images[p.image];
        if (p.alpha <= 0 || p.w <= 0 || p.h <= 0) continue;
        const int n = 1; // like the console: no smaller copies of an image, so a wrong size would show
        for (int y = p.y < 0 ? 0 : int(p.y); y < H && y < p.y + p.h; y++)
            for (int x = p.x < 0 ? 0 : int(p.x); x < W && x < p.x + p.w; x++) {
                float c[4] = {};
                for (int k = 0; k < n * n; k++) {
                    const float tx = (x + (k % n + .5f) / n - p.x) / p.w * t.w - .5f, ty = (y + (k / n + .5f) / n - p.y) / p.h * t.h - .5f;
                    const int ix = int(tx + 1) - 1, iy = int(ty + 1) - 1;
                    for (int q = 0; q < 4; q++) {
                        const int xx = ix + (q & 1), yy = iy + (q >> 1);
                        if (xx < 0 || yy < 0 || xx >= t.w || yy >= t.h) continue;
                        const float f = (q & 1 ? tx - ix : 1 - tx + ix) * (q >> 1 ? ty - iy : 1 - ty + iy);
                        const unsigned char *o = &t.p[(size_t(yy) * t.w + xx) * 4];
                        const float al = f * o[3] / 255 / (n * n);
                        for (int j = 0; j < 3; j++) c[j] += al * o[j];
                        c[3] += al;
                    }
                }
                float *d = &out[(size_t(y) * W + x) * 3];
                for (int j = 0; j < 3; j++) d[j] = d[j] * (1 - c[3] * p.alpha) + c[j] * p.alpha;
            }
    }
    FILE *f = fopen(a[4], "wb");
    for (float v : out) fputc(v > 255 ? 255 : int(v + .5f), f);
    fclose(f);
    printf("theme %d: %d sprites\n", int(theme), s.count);
}
