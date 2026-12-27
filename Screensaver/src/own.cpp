// SPDX-License-Identifier: GPL-3.0-or-later
#include "own.h"
#include "assets.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <memory>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#ifdef _WIN32
#include <direct.h>
#include <sys/utime.h>
#define mkdir(a, b) _mkdir(a)
#else
#include <utime.h>
#endif
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Weverything"
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_NO_STDIO
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_ONLY_BMP
#define STBI_MAX_DIMENSIONS 16384
#include "../vendor/stb/stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#define STBI_WRITE_NO_STDIO
#include "../vendor/stb/stb_image_write.h"
#pragma clang diagnostic pop
using scene::OwnLayer;
using scene::OwnTheme;

static constexpr size_t kLargest = 48u << 20;   // bytes of one file
static constexpr long long kPixels = 64000000;  // of one picture
static constexpr int kWide = 3840, kHigh = 2160;

// ---- files ----
static std::string clean(const std::string &s) {
    const auto a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
static std::string small(std::string s) { for (char &c : s) if (c >= 'A' && c <= 'Z') c = char(c + 32); return s; }
static bool ends(const std::string &s, const char *end) { const size_t n = strlen(end); return s.size() > n && small(s.substr(s.size() - n)) == end; }
static bool is_picture(const std::string &s) { return ends(s, ".jpg") || ends(s, ".jpeg") || ends(s, ".png") || ends(s, ".bmp"); }
static bool is_text(const std::string &s) { return small(s) == "theme.txt"; }
bool own_folder_name(const std::string &s) {
    if (s.empty() || s.size() > 80 || s[0] == '.' || s[0] == ' ' || s.back() == ' ') return false;
    for (unsigned char c : s) if (c < 32 || c == 127 || c == '/' || c == '\\' || c == ':') return false;
    return true;
}
std::uint32_t own_hash(const std::string &s, std::uint32_t h) { for (unsigned char c : s) h = (h ^ c) * 16777619u; return h; }
struct Found { std::string name; long long size, time; bool folder; };
static std::vector<Found> look_in(const std::string &folder) { // in the order of their names; hidden files are left out
    std::vector<Found> found;
    if (DIR *d = opendir(folder.c_str())) {
        while (const dirent *e = readdir(d)) {
            const std::string name = e->d_name;
            struct stat s{};
            if (!own_folder_name(name) || stat((folder + "/" + name).c_str(), &s)) continue;
            if (S_ISDIR(s.st_mode) || S_ISREG(s.st_mode)) found.push_back({name, (long long)s.st_size, (long long)s.st_mtime, S_ISDIR(s.st_mode)});
            if (found.size() >= 500) break;
        }
        closedir(d);
    }
    std::sort(found.begin(), found.end(), [](const Found &a, const Found &b) { const std::string x = small(a.name), y = small(b.name); return x == y ? a.name < b.name : x < y; });
    return found;
}
static std::string read_all(const std::string &path, size_t most = kLargest) {
    std::string s;
    if (FILE *f = fopen(path.c_str(), "rb")) {
        static constexpr size_t part = 1 << 18;
        for (size_t at = 0;;) {
            s.resize(at + part);
            const size_t n = fread(&s[at], 1, part, f);
            at += n;
            s.resize(at);
            if (n < part) break;
            if (at > most) { s.clear(); break; }
        }
        fclose(f);
    }
    return s;
}

// ---- theme.txt ----
static bool number_of(const std::string &text, float low, float high, float &v) {
    std::string t = clean(text);
    for (char &c : t) if (c == ',') c = '.';
    if (!t.empty() && t.back() == '%') t.pop_back();
    char *rest;
    const float n = strtof(t.c_str(), &rest);
    if (t.empty() || *clean(rest).c_str() || !(n >= low && n <= high)) return false;
    v = n;
    return true;
}
static bool range_of(const std::string &text, float low, float high, float (&v)[2]) { // "20" or "20-60"
    const size_t dash = text.find('-', 1);
    float a, b;
    if (!number_of(text.substr(0, dash), low, high, a)) return false;
    b = a;
    if (dash != std::string::npos && !number_of(text.substr(dash + 1), low, high, b)) return false;
    v[0] = std::min(a, b);
    v[1] = std::max(a, b);
    return true;
}
static bool yes_no(const std::string &v, bool &b) { if (v != "yes" && v != "no") return false; b = v == "yes"; return true; }
static const char *const kOurs[][2] = {{"flake", "flake_l"}, {"crystal", "crystal_1"}, {"star", "star_l_white"}, {"firefly", "firefly"}, {"ember", "ember_m"}, {"petal", "petal_1"}, {"spark", "spark_l_gold"},
                                       {"light", "light_blue"}, {"lantern", "lantern_l"}, {"jellyfish", "jelly_m_1"}, {"moon", "moon_l"}, {"plankton", "plankton"}};
static bool set_line(OwnPlan &p, const std::string &key, const std::string &value) {
    OwnTheme &t = p.theme;
    const std::string v = small(value);
    float n;
    if (!t.layers) {
        if (key == "name") { if (value.empty()) return false; p.name = value.substr(0, 60); }
        else if (key == "effect") {
            if (v == "none") { t.effect = 0; return true; }
            for (unsigned i = 1; i < scene::ThemeCount; i++) if (v == scene::theme_names[i]) { t.effect = i; return true; }
            return false;
        } else if (key == "seconds") return number_of(v, 5, 3600, t.seconds);
        else if (key == "zoom") { bool b; if (!yes_no(v, b)) return false; t.zoom = b; }
        else if (key == "fit") { if (v != "fill" && v != "whole") return false; p.whole = v == "whole"; }
        else if (key == "brightness") { if (!number_of(v, 0, 100, n)) return false; t.light = n / 100; }
        else return false;
        return true;
    }
    OwnLayer &l = t.layer[t.layers - 1];
    if (key == "image") {
        std::string &image = p.images[t.layers - 1];
        if (is_picture(value) && own_folder_name(value)) { image = value; return true; }
        for (const auto &o : kOurs) if (v == o[0]) { image = o[1]; return true; }
        return false;
    }
    if (key == "count") { if (!number_of(v, 1, 400, n)) return false; l.count = std::uint32_t(n); return true; }
    if (key == "size") return range_of(v, 1, 1000, l.size);
    if (key == "speed") return range_of(v, 0, 3000, l.speed);
    if (key == "life") return range_of(v, 0, 600, l.life);
    if (key == "sway") return number_of(v, 0, 500, l.sway);
    if (key == "twinkle") { if (!number_of(v, 0, 100, n)) return false; l.twinkle = n / 100; return true; }
    if (key == "brightness") { float both[2]; if (!range_of(v, 0, 100, both)) return false; for (int i = 0; i < 2; i++) l.light[i] = both[i] / 100; return true; }
    if (key == "direction") {
        static const struct { const char *name; float angle; } words[] = {{"right", 0}, {"down", 90}, {"left", 180}, {"up", 270}};
        for (const auto &w : words) if (v == w.name) { l.direction = w.angle; return true; }
        return number_of(v, 0, 360, l.direction);
    }
    return false;
}
static std::string valid_utf8(const std::string &s) { // what is not UTF-8 becomes a question mark, and is never cut in the middle
    std::string o;
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = (unsigned char)s[i];
        const size_t n = c < 0x80 ? 1 : c >= 0xc2 && c < 0xe0 ? 2 : c >= 0xe0 && c < 0xf0 ? 3 : c >= 0xf0 && c < 0xf5 ? 4 : 0;
        bool ok = n && i + n <= s.size();
        for (size_t k = 1; ok && k < n; k++) ok = ((unsigned char)s[i + k] & 0xc0) == 0x80;
        if (!ok) { if (c < 0x80 || c >= 0xc0) o += '?'; i++; continue; }
        if (c < 32 || c == 127) o += ' '; else o.append(s, i, n);
        i += n;
    }
    return o;
}
OwnPlan own_plan(const std::string &folder) {
    OwnPlan p;
    p.name = folder.substr(folder.find_last_of('/') + 1);
    p.theme.mark = scene::kOwnMark;
    p.theme.seconds = 20;
    p.theme.light = 1;
    p.theme.zoom = 1;
    const std::vector<Found> files = look_in(folder);
    for (const Found &f : files) if (!f.folder && is_text(f.name)) {
        const std::string text = read_all(folder + "/" + f.name, 65536);
        int line = 0;
        bool ignore = false;
        for (size_t at = 0; at < text.size();) {
            size_t end = text.find('\n', at);
            if (end == std::string::npos) end = text.size();
            std::string s = clean(text.substr(at, end - at));
            at = end + 1;
            line++;
            if (s.rfind("\xef\xbb\xbf", 0) == 0) s = clean(s.substr(3)); // Windows editors put this at the start
            if (s.empty() || s[0] == '#') continue;
            bool ok = false;
            if (small(s) == "[particles]") {
                ok = p.theme.layers < scene::kOwnLayers;
                ignore = !ok;
                if (ok) {
                    OwnLayer &l = p.theme.layer[p.theme.layers++];
                    l.count = 60; l.size[0] = 20; l.size[1] = 50; l.speed[0] = 30; l.speed[1] = 80; l.light[0] = l.light[1] = 1; l.direction = 90;
                }
            } else if (const size_t equal = s.find('='); equal != std::string::npos) ok = ignore || set_line(p, small(clean(s.substr(0, equal))), clean(s.substr(equal + 1)));
            if (!ok && !p.line) p.line = line;
        }
        break;
    }
    p.name = valid_utf8(p.name);
    for (const Found &f : files) {
        if (f.folder || !is_picture(f.name) || small(f.name).rfind("preview.", 0) == 0 || int(p.pictures.size()) >= scene::kOwnPictures) continue;
        bool taken = false;
        for (unsigned i = 0; i < p.theme.layers; i++) taken |= small(p.images[i]) == small(f.name);
        if (!taken) p.pictures.push_back(f.name);
    }
    for (unsigned i = 0; i < p.theme.layers; i++) for (const Found &f : files) if (small(p.images[i]) == small(f.name)) p.images[i] = f.name; // the stick does not care about capitals, the console does
    return p;
}

// ---- pictures ----
struct Pixels { int w = 0, h = 0, n = 0; std::unique_ptr<unsigned char, void (*)(void *)> p{nullptr, free}; };
static int turned(const std::string &file) { // photos of a phone lie on their side and only say so: the orientation in the Exif part
    const auto *b = (const unsigned char *)file.data();
    const size_t size = file.size();
    if (size < 4 || b[0] != 0xff || b[1] != 0xd8) return 1;
    for (size_t at = 2; at + 4 <= size && b[at] == 0xff && b[at + 1] != 0xda;) {
        const size_t length = size_t(b[at + 2]) << 8 | b[at + 3], start = at + 10, end = std::min(size, at + 2 + length);
        if (length < 2) break;
        if (b[at + 1] == 0xe1 && start + 8 <= end && !memcmp(b + at + 4, "Exif\0", 6)) {
            const bool little = b[start] == 'I';
            const auto two = [&](size_t o) -> size_t { return o + 2 > end ? 0 : little ? size_t(b[o] | b[o + 1] << 8) : size_t(b[o] << 8 | b[o + 1]); };
            const auto four = [&](size_t o) -> size_t { return little ? two(o) | two(o + 2) << 16 : two(o) << 16 | two(o + 2); };
            const size_t table = start + four(start + 4), count = table < end ? two(table) : 0;
            for (size_t i = 0; i < count && table + 14 + i * 12 <= end; i++) if (two(table + 2 + i * 12) == 0x112) { const int v = int(two(table + 10 + i * 12)); return v >= 1 && v <= 8 ? v : 1; }
        }
        at += 2 + length;
    }
    return 1;
}
static Pixels decode(const std::string &file, int channels) {
    Pixels o;
    int w = 0, h = 0, n = 0;
    const auto *b = (const stbi_uc *)file.data();
    if (file.empty() || !stbi_info_from_memory(b, int(file.size()), &w, &h, &n) || w < 1 || h < 1 || (long long)w * h > kPixels) return o;
    unsigned char *p = stbi_load_from_memory(b, int(file.size()), &w, &h, &n, channels);
    if (!p) return o;
    o.p.reset(p);
    o.w = w; o.h = h; o.n = channels;
    const int way = turned(file);
    if (way == 1) return o;
    const bool swap = way >= 5;
    auto *q = (unsigned char *)malloc(size_t(w) * h * channels);
    if (!q) return o;
    const int W = swap ? h : w;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        const int rx = w - 1 - x, ry = h - 1 - y;
        const int to[8][2] = {{x, y}, {rx, y}, {rx, ry}, {x, ry}, {y, x}, {ry, x}, {ry, rx}, {y, rx}};
        memcpy(q + (size_t(to[way - 1][1]) * W + to[way - 1][0]) * channels, p + (size_t(y) * w + x) * channels, size_t(channels));
    }
    o.p.reset(q);
    if (swap) std::swap(o.w, o.h);
    return o;
}
// A part of the picture in a new size. Every point is the weighted mean of all points that fall on it, so that nothing flickers
struct Weights { int first; std::vector<float> w; };
static std::vector<Weights> weights(float from, float length, int all, int to) {
    std::vector<Weights> v(static_cast<size_t>(to));
    const float step = length / float(to), reach = std::max(1.0f, step);
    for (int i = 0; i < to; i++) {
        const float middle = from + (float(i) + 0.5f) * step - 0.5f;
        const int a = std::max(0, int(std::floor(middle - reach)) + 1), b = std::min(all - 1, int(std::ceil(middle + reach)) - 1);
        Weights &q = v[size_t(i)];
        q.first = std::min(a, all - 1);
        float sum = 0;
        for (int k = a; k <= b; k++) { const float f = std::max(0.0f, 1 - std::fabs(float(k) - middle) / reach); q.w.push_back(f); sum += f; }
        if (sum <= 0) { q.first = std::clamp(int(middle + 0.5f), 0, all - 1); q.w.assign(1, 1); sum = 1; }
        for (float &f : q.w) f /= sum;
    }
    return v;
}
static std::vector<unsigned char> resize(const Pixels &in, float x, float y, float w, float h, int W, int H) {
    const int n = in.n;
    std::vector<unsigned char> out(size_t(W) * H * n);
    const auto across = weights(x, w, in.w, W), down = weights(y, h, in.h, H);
    size_t most = 1;
    for (const auto &d : down) most = std::max(most, d.w.size());
    std::vector<std::vector<float>> rows(most + 1, std::vector<float>(size_t(W) * n));
    std::vector<int> have(most + 1, -1);
    std::vector<float> sum(size_t(W) * n);
    for (int j = 0; j < H; j++) {
        const Weights &d = down[size_t(j)];
        std::fill(sum.begin(), sum.end(), 0.0f);
        for (size_t k = 0; k < d.w.size(); k++) {
            const int line = d.first + int(k);
            const size_t place = size_t(line) % rows.size();
            std::vector<float> &r = rows[place];
            if (have[place] != line) {
                have[place] = line;
                const unsigned char *p = in.p.get() + size_t(line) * in.w * n;
                for (int i = 0; i < W; i++) {
                    const Weights &a = across[size_t(i)];
                    float c[4] = {};
                    const unsigned char *q = p + size_t(a.first) * n;
                    for (const float f : a.w) {
                        const float g = n == 4 ? f * float(q[3]) / 255 : f; // color counts as much as it can be seen
                        for (int m = 0; m < 3; m++) c[m] += g * q[m];
                        if (n == 4) c[3] += f * q[3];
                        q += n;
                    }
                    for (int m = 0; m < n; m++) r[size_t(i) * n + m] = c[m];
                }
            }
            for (size_t i = 0; i < sum.size(); i++) sum[i] += d.w[k] * r[i];
        }
        unsigned char *o = &out[size_t(j) * W * n];
        for (int i = 0; i < W; i++) {
            const float *c = &sum[size_t(i) * n];
            const float back = n == 4 && c[3] > 0 ? 255 / c[3] : 1;
            for (int m = 0; m < n; m++) o[i * n + m] = (unsigned char)std::min(255.0f, c[m] * (m < 3 ? back : 1) + 0.5f);
        }
    }
    return out;
}
static void on_black(Pixels &p) { // 4 channels to 3
    unsigned char *q = p.p.get();
    for (size_t i = 0, all = size_t(p.w) * p.h; i < all; i++) for (int m = 0; m < 3; m++) q[i * 3 + m] = (unsigned char)(q[i * 4 + m] * q[i * 4 + 3] / 255);
    p.n = 3;
}
static void collect(void *to, void *data, int size) { ((std::string *)to)->append((const char *)data, size_t(size)); }
static std::string jpeg(const std::vector<unsigned char> &p, int w, int h, int quality) { std::string s; stbi_write_jpg_to_func(collect, &s, w, h, 3, p.data(), quality); return s; }
static std::string png(const std::vector<unsigned char> &p, int w, int h) { std::string s; stbi_write_png_to_func(collect, &s, w, h, 4, p.data(), w * 4); return s; }
static Pixels photo(const std::string &path) {
    Pixels p = decode(read_all(path), ends(path, ".png") ? 4 : 3);
    if (p.p && p.n == 4) on_black(p);
    return p;
}
static Pixels sprite(const std::string &folder, const std::string &image) { // a file of the user, or one of our images
    for (unsigned i = 0; i < image_asset_count; i++) if (image == image_assets[i].name) return decode(std::string((const char *)image_assets[i].data, image_assets[i].size), 4);
    return decode(read_all(folder + "/" + image), 4);
}

std::string own_image_name(std::uint32_t id, int image) {
    char t[64];
    const int i = image - scene::kOwnFirst;
    snprintf(t, sizeof t, "screensaver_own_%08x_%d.%s", (unsigned)id, i, i < scene::kOwnPictures ? "jpg" : "png");
    return t;
}
std::string own_file_name(std::uint32_t id) { char t[64]; snprintf(t, sizeof t, "screensaver_own_%08x.bin", (unsigned)id); return t; }
bool own_build(const std::string &folder, std::uint32_t id, const OwnWrite &write, std::string &unread) {
    OwnPlan plan = own_plan(folder);
    OwnTheme t = plan.theme;
    t.id = id;
    t.pictures = 0;
    unread.clear();
    for (const std::string &file : plan.pictures) {
        const Pixels p = photo(folder + "/" + file);
        if (!p.p) { if (unread.empty()) unread = valid_utf8(file); continue; }
        float w = float(p.w), h = float(p.h);
        int W, H;
        if (plan.whole) { // all of it, with black beside it
            const float k = std::min({float(kWide) / w, float(kHigh) / h});
            t.place[t.pictures][0] = std::max(0.01f, w * k / kWide);
            t.place[t.pictures][1] = std::max(0.01f, h * k / kHigh);
            const float less = std::min(1.0f, k); // never larger than it is
            W = std::max(1, int(w * less + 0.5f)); H = std::max(1, int(h * less + 0.5f));
        } else { // the middle of it, 16 to 9
            t.place[t.pictures][0] = t.place[t.pictures][1] = 1;
            if (w * 9 > h * 16) w = h * 16 / 9; else h = w * 9 / 16;
            const float less = std::min(1.0f, float(kWide) / w);
            W = std::max(1, int(w * less + 0.5f)); H = std::max(1, int(h * less + 0.5f));
        }
        if (!write(own_image_name(id, scene::kOwnFirst + int(t.pictures)), jpeg(resize(p, (float(p.w) - w) / 2, (float(p.h) - h) / 2, w, h, W, H), W, H, 93))) return false;
        t.pictures++;
    }
    t.layers = 0;
    for (unsigned i = 0; i < plan.theme.layers; i++) {
        const Pixels p = plan.images[i].empty() ? Pixels() : sprite(folder, plan.images[i]);
        if (!p.p) { if (unread.empty()) unread = valid_utf8(plan.images[i].empty() ? "image" : plan.images[i]); continue; }
        OwnLayer &l = t.layer[t.layers] = plan.theme.layer[i];
        l.shape = std::clamp(float(p.h) / float(p.w), 0.02f, 50.0f);
        l.versions = 0;
        for (float w = l.size[1]; l.versions < scene::kOwnVersions; w /= 1.7f) { // two pixels for each unit, if the image has that many
            const int W = std::clamp(int(std::min(w * 2, float(p.w)) + 0.5f), 1, 2048), H = std::clamp(int(float(W) * l.shape + 0.5f), 1, 2048);
            if (!write(own_image_name(id, scene::kOwnFirst + scene::kOwnPictures + int(t.layers) * scene::kOwnVersions + int(l.versions)), png(resize(p, 0, 0, float(p.w), float(p.h), W, H), W, H))) return false;
            l.widths[l.versions++] = std::max(0.5f, w);
            if (w / 1.7f < l.size[0] * 0.98f || w < 3) break;
        }
        t.layers++;
    }
    if (!scene::usable(t)) return false;
    return write(own_file_name(id), std::string((const char *)&t, sizeof t));
}
std::string own_thumb(const std::string &folder) {
    constexpr int W = 1280, H = 720; // also fills the menu
    Pixels p;
    for (const char *name : {"/preview.jpg", "/preview.png"}) if (!p.p) p = photo(folder + name);
    const OwnPlan plan = own_plan(folder);
    for (size_t i = 0; i < plan.pictures.size() && !p.p; i++) p = photo(folder + "/" + plan.pictures[i]);
    if (p.p) {
        float w = float(p.w), h = float(p.h);
        if (w * 9 > h * 16) w = h * 16 / 9; else h = w * 9 / 16;
        return jpeg(resize(p, (float(p.w) - w) / 2, (float(p.h) - h) / 2, w, h, W, H), W, H, 85);
    }
    std::vector<unsigned char> out(size_t(W) * H * 3); // no picture: some of the particles on black
    for (unsigned i = 0; i < plan.theme.layers; i++) {
        const Pixels q = plan.images[i].empty() ? Pixels() : sprite(folder, plan.images[i]);
        if (!q.p) continue;
        for (int k = 0; k < 9; k++) {
            const int size = 62 + k * 40 % 141, w = q.w >= q.h ? size : std::max(1, size * q.w / q.h), h = q.w >= q.h ? std::max(1, size * q.h / q.w) : size;
            const int x0 = 37 + int(own_hash(std::to_string(k * 7 + int(i))) % unsigned(W - w - 74)), y0 = 25 + int(own_hash(std::to_string(k * 31 + int(i) + 99)) % unsigned(H - h - 50));
            const auto s = resize(q, 0, 0, float(q.w), float(q.h), w, h);
            for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) for (int m = 0; m < 3; m++) {
                const unsigned char *c = &s[(size_t(y) * w + x) * 4];
                unsigned char &d = out[(size_t(y0 + y) * W + x0 + x) * 3 + m];
                d = (unsigned char)((d * (255 - c[3]) + c[m] * c[3]) / 255);
            }
        }
    }
    return jpeg(out, W, H, 85);
}

// ---- folders ----
std::vector<OwnEntry> own_list(const std::string &root) {
    std::vector<OwnEntry> list;
    for (const Found &f : look_in(root)) {
        if (!f.folder || int(list.size()) >= kOwnThemes) continue;
        const std::string path = root + "/" + f.name;
        const OwnPlan p = own_plan(path);
        if (p.pictures.empty() && !p.theme.layers && !p.theme.effect) continue;
        OwnEntry e;
        e.folder = f.name;
        e.name = p.name;
        e.key = own_hash(f.name);
        e.line = p.line;
        e.version = own_hash("1/" + f.name); // the number goes up if the images are made in another way
        for (const Found &g : look_in(path)) if (is_picture(g.name) || is_text(g.name)) e.version = own_hash(g.name + "/" + std::to_string(g.size) + "/" + std::to_string(g.time), e.version);
        bool twice = false;
        for (const OwnEntry &o : list) twice |= o.key == e.key;
        if (!twice) list.push_back(e);
    }
    return list;
}
static bool copy(const std::string &from, const std::string &to, const Found &f) {
    FILE *in = fopen(from.c_str(), "rb"), *out = in ? fopen((to + ".new").c_str(), "wb") : nullptr;
    bool ok = out;
    long long all = 0;
    if (ok) {
        std::vector<char> b(1 << 18);
        for (size_t n; ok && (n = fread(b.data(), 1, b.size(), in)) > 0; all += (long long)n) ok = fwrite(b.data(), 1, n, out) == n;
        ok = !ferror(in) && ok;
    }
    if (in) fclose(in);
    if (out) ok = !fclose(out) && ok;
    ok = ok && all == f.size;
#ifdef _WIN32
    if (ok) unlink(to.c_str());
#endif
    ok = ok && !rename((to + ".new").c_str(), to.c_str());
    if (!ok) { unlink((to + ".new").c_str()); return false; }
    utimbuf t{};
    t.actime = t.modtime = (time_t)f.time;
    utime(to.c_str(), &t); // so that the same file is not copied again
    return true;
}
static bool copy_folder(const std::string &from, const std::string &to) { // true: something is new
    const std::vector<Found> files = look_in(from);
    bool good = false, news = false;
    for (const Found &f : files) good |= !f.folder && (is_picture(f.name) || is_text(f.name));
    if (!good) return false;
    mkdir(to.c_str(), 0777);
    int count = 0;
    for (const Found &f : files) {
        if (f.folder || f.size > (long long)kLargest || !(is_picture(f.name) || is_text(f.name)) || ++count > scene::kOwnPictures + 20) continue;
        struct stat old{};
        const std::string path = to + "/" + f.name;
        const long long off = !stat(path.c_str(), &old) && old.st_size == f.size ? (long long)old.st_mtime - f.time : 99;
        if (off >= -2 && off <= 2) continue; // FAT only knows every other second
        news |= copy(from + "/" + f.name, path, f);
    }
    return news;
}
int own_import(const std::string &stick, const std::string &root) {
    int news = 0;
    mkdir(root.c_str(), 0777);
    news += copy_folder(stick, root + "/Pictures"); // pictures that are in no folder of their own
    for (const Found &f : look_in(stick)) if (f.folder) news += copy_folder(stick + "/" + f.name, root + "/" + f.name);
    return news;
}
bool own_remove(const std::string &root, const std::string &folder) { // only what belongs to a theme; a folder with other things in it stays
    if (!own_folder_name(folder)) return false;
    const std::string path = root + "/" + folder;
    bool ok = true;
    for (const Found &f : look_in(path)) if (!f.folder && (is_picture(f.name) || is_text(f.name))) ok = !unlink((path + "/" + f.name).c_str()) && ok;
    rmdir(path.c_str());
    return ok;
}
