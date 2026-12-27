// SPDX-License-Identifier: GPL-3.0-or-later
// Themes of the user on a PC. "own_test test <folder with test pictures> <empty folder>": tests
// "own_test build <theme folder> <folder>": what the console would get, for host/render.cpp
#include "../src/own.h"
#include "../src/saver.h"
#include <chrono>
#include <direct.h>
#include <sys/stat.h>
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#pragma clang diagnostic ignored "-Weverything"
#include "../vendor/stb/stb_image.h"
static int bad;
static void check(bool ok, const char *what) { printf("%s %s\n", ok ? "ok   " : "WRONG", what); bad += !ok; fflush(stdout); }
static void put(const std::string &path, const std::string &data) { if (FILE *f = fopen(path.c_str(), "wb")) { fwrite(data.data(), 1, data.size(), f); fclose(f); } }
static std::string get(const std::string &path) { std::string s; if (FILE *f = fopen(path.c_str(), "rb")) { char b[65536]; for (size_t n; (n = fread(b, 1, sizeof b, f)) > 0;) s.append(b, n); fclose(f); } return s; }
static bool there(const std::string &path) { struct stat s; return !stat(path.c_str(), &s); }
struct Image { int w = 0, h = 0, n = 0; unsigned char *p = nullptr; const unsigned char *at(float x, float y) const { return p + (size_t(y * float(h - 1)) * w + size_t(x * float(w - 1))) * 4; } };
static Image open(const std::string &path) { Image i; const std::string d = get(path); i.p = stbi_load_from_memory((const stbi_uc *)d.data(), int(d.size()), &i.w, &i.h, &i.n, 4); return i; }
static OwnWrite into(const std::string &folder) { return [folder](const std::string &name, const std::string &data) { put(folder + "/" + name, data); return !data.empty(); }; }
static scene::OwnTheme theme_of(const std::string &folder, std::uint32_t id) { scene::OwnTheme t{}; const std::string d = get(folder + "/" + own_file_name(id)); if (d.size() == sizeof t) memcpy(&t, d.data(), sizeof t); return t; }

int main(int, char **a) {
    std::string unread;
    if (!strcmp(a[1], "build")) { const bool ok = own_build(a[2], 1, into(a[3]), unread); printf("%d %s\n", ok, unread.c_str()); return !ok; }
    const std::string test = a[2], out = a[3], root = out + "/themes", stick = out + "/stick";
    for (const auto &d : {out, root, stick, stick + "/Mine", stick + "/Empty", stick + "/.Trashes"}) _mkdir(d.c_str());
    // the pictures: 4 to 3 and very large, PNG, small, upright from a phone, broken
    const auto began = std::chrono::steady_clock::now();
    check(own_build(test, 7, into(out), unread) && unread == "5 broken.jpg", "pictures made, the broken one is named and left out");
    printf("      %.1f s\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count());
    const scene::OwnTheme t = theme_of(out, 7);
    check(scene::usable(t) && t.pictures == 4 && !t.layers && t.zoom && t.seconds == 20 && t.light == 1, "without a theme.txt: a slide show");
    Image i[4];
    for (int k = 0; k < 4; k++) i[k] = open(out + "/" + own_image_name(7, scene::kOwnFirst + k));
    check(i[0].w == 3840 && i[0].h == 2160 && i[1].w == 3840 && i[1].h == 2160 && i[2].w == 1280 && i[2].h == 720 && i[3].w == 3000 && i[3].h == 1688, "never larger than the screen, never made larger, 16 to 9");
    const auto red = [](const unsigned char *c) { return c[0] > 200 && c[1] < 60; };
    const auto green = [](const unsigned char *c) { return c[1] > 200 && c[0] < 60; };
    check(green(i[0].at(0.01f, 0.5f)) && !red(i[0].at(0.5f, 0.005f)) && red(i[1].at(0.5f, 0.005f)) && red(i[2].at(0.5f, 0.005f)), "the middle is kept, nothing is mirrored");
    check(green(i[3].at(0.01f, 0.5f)) && !green(i[3].at(0.99f, 0.5f)), "a photo that lies on its side is turned upright");
    // theme.txt
    put(stick + "/Mine/THEME.TXT", "\xef\xbb\xbf# note\r\nname = <b>\"M\xc3\xbcne\\\" \xff\r\nfit = whole\r\neffect = snow\r\nseconds=5\r\nbrightness = 40 %\r\nnonsense\r\nzoom = no\r\n[particles]\r\nimage = DOT.png\r\ncount = 5000\r\ncount = 12\r\nsize = 60 - 20\r\nspeed=10,5\r\ndirection = up\r\ntwinkle = 50\r\nbrightness = 30-90\r\nlife = 4-8\r\n[particles]\r\nimage = petal\r\n");
    put(stick + "/Mine/dot.png", get(out + "/../../images/firefly.png"));
    put(stick + "/Mine/upright.jpg", get(test + "/4 upright.jpg"));
    put(stick + "/Mine/readme.doc", "x"); put(stick + "/loose.jpg", get(test + "/3 small.jpg")); put(stick + "/.Trashes/x.jpg", "x"); put(stick + "/._loose.jpg", "x");
    const OwnPlan p = own_plan(stick + "/Mine");
    check(p.name == "<b>\"M\xc3\xbcne\\\" ?" && p.line == 7 && p.whole && p.theme.effect == scene::Snow && p.theme.seconds == 5 && p.theme.light > 0.39f && p.theme.light < 0.41f && !p.theme.zoom, "theme.txt: byte order mark, capitals, percent, the line with nonsense");
    const scene::OwnLayer &l = p.theme.layer[0];
    check(p.theme.layers == 2 && p.images[0] == "dot.png" && p.images[1] == "petal_1" && l.count == 12 && l.size[0] == 20 && l.size[1] == 60 && l.speed[0] == 10.5f && l.direction == 270 && l.twinkle == 0.5f && l.life[1] == 8, "particles: ranges either way round, too large a number is left out");
    check(p.pictures == std::vector<std::string>({"upright.jpg"}), "the image of the particles is not in the slide show");
    // from the stick
    check(own_import(stick, root) == 2 && there(root + "/Mine/dot.png") && there(root + "/Pictures/loose.jpg") && !there(root + "/Mine/readme.doc") && !there(root + "/Empty") && !there(root + "/.Trashes") && !there(root + "/Pictures/._loose.jpg"), "copied from the stick: only what belongs to a theme");
    check(own_import(stick, root) == 0, "not copied again");
    std::vector<OwnEntry> list = own_list(root);
    check(list.size() == 2 && list[0].folder == "Mine" && list[1].folder == "Pictures" && list[0].line == 7 && list[0].key != list[1].key, "the list of themes");
    put(stick + "/Mine/dot.png", get(out + "/../../images/ember_m.png"));
    const std::uint32_t before = list[0].version;
    check(own_import(stick, root) == 1 && own_list(root)[0].version != before, "a changed picture is noticed");
    check(own_build(root + "/Mine", 9, into(out), unread) && unread.empty(), "made with particles");
    const scene::OwnTheme m = theme_of(out, 9);
    const Image tall = open(out + "/" + own_image_name(9, scene::kOwnFirst)), dot = open(out + "/" + own_image_name(9, scene::kOwnFirst + scene::kOwnPictures));
    check(m.pictures == 1 && tall.w == 1620 && tall.h == 2160 && m.place[0][0] > 0.42f && m.place[0][0] < 0.43f && m.place[0][1] == 1, "fit = whole: all of the picture, black beside it");
    check(m.layers == 2 && m.layer[0].versions == 3 && dot.w == 52 && dot.at(0.5f, 0.5f)[3] > 200 && dot.at(0, 0)[3] == 0 && open(out + "/" + own_image_name(9, scene::kOwnFirst + scene::kOwnPictures + 3)).p, "particles in several sizes, still transparent, ours too");
    for (const char *folder : {"/Mine", "/Pictures"}) { const std::string j = own_thumb(root + folder); int w = 0, h = 0, n = 0; check(stbi_info_from_memory((const stbi_uc *)j.data(), int(j.size()), &w, &h, &n) && w == 416 && h == 234, "small picture for the menu"); }
    // nothing usable, or meant to do harm
    _mkdir((root + "/Broken").c_str()); put(root + "/Broken/a.jpg", get(test + "/5 broken.jpg")); put(root + "/Broken/b.png", "\x89PNG\r\n\x1a\n");
    check(!own_build(root + "/Broken", 3, into(out), unread) && unread == "a.jpg" && !there(out + "/" + own_file_name(3)), "only broken pictures: no theme");
    std::string huge = get(out + "/" + own_image_name(9, scene::kOwnFirst + scene::kOwnPictures)); huge[16] = 0; huge[17] = 0; huge[18] = 0x3f; huge[20] = 0; huge[21] = 0; huge[22] = 0x3f; // says that it has 16000 x 16000 points
    put(root + "/Broken/a.jpg", ""); put(root + "/Broken/b.png", huge);
    check(!own_build(root + "/Broken", 3, into(out), unread), "a picture that only pretends to be huge");
    int survived = 0; // damaged in many places: whatever comes out, it must not crash
    for (const char *name : {"/3 small.jpg", "/../../images/ember_m.png"}) { const std::string whole = get(name[1] == '.' ? out + name : test + name); unsigned r = 5; for (int k = 0; k < 60; k++) { std::string d = whole; for (int q = 0; q < 6; q++) { r = r * 1664525 + 1013904223; d[(r >> 8) % d.size()] = char(r >> 3); } put(root + "/Broken/b.png", d); own_thumb(root + "/Broken"); survived++; } }
    check(survived == 120, "120 damaged pictures");
    check(!own_folder_name("..") && !own_folder_name("a/b") && !own_folder_name("a\\b") && !own_folder_name("") && !own_folder_name("a\nb") && own_folder_name("Mein Urlaub 2026 \xc3\xbc"), "names of folders");
    scene::OwnTheme q = m; q.layer[0].size[0] = 0.0f / 0.0f; scene::OwnTheme r = m; r.pictures = 41; scene::OwnTheme s = m; s.effect = 99;
    check(scene::usable(m) && !scene::usable(q) && !scene::usable(r) && !scene::usable(s) && !scene::usable(scene::OwnTheme{}), "the helper checks the numbers once more");
    const Settings set = parse_settings("theme = own/Mein Urlaub"), back = parse_settings(settings_text(set));
    check(set.theme == scene::Own && set.own == "Mein Urlaub" && back.theme == scene::Own && back.own == set.own && parse_settings("theme = own/../x").theme == scene::Stars, "in the settings file");
    put(root + "/Mine/diary.txt", "x");
    check(own_remove(root, "Mine") && there(root + "/Mine/diary.txt") && !there(root + "/Mine/dot.png") && own_remove(root, "Pictures") && !there(root + "/Pictures") && !own_remove(root, "../stick"), "removed, but nothing else in the folder");
    printf("%s\n", bad ? "FAILED" : "PASSED");
    return bad != 0;
}
