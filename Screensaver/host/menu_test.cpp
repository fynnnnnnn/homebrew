// SPDX-License-Identifier: GPL-3.0-or-later
// The menu on a PC. Without arguments: tests. "menu.exe serve": to look at it, http://127.0.0.1:9320/
#include "../src/menu.h"
#include "../src/tile.h"
#include <algorithm>
#include <winsock2.h>
static int bad;
static void check(bool ok, const char *what) { printf("%s %s\n", ok ? "ok   " : "WRONG", what); bad += !ok; }
static Shared s;
static std::string ask(const std::string &line, const std::string &more = "X-Screensaver: 1\r\n", const std::string &host = "127.0.0.1:9320") { return menu_answer(s, line + " HTTP/1.1\r\nHost: " + host + "\r\n" + more + "\r\n", 9320); }
static bool has(const std::string &a, const std::string &b) { return a.find(b) != a.npos; }
int main(int argc, char **) {
    WSADATA d; WSAStartup(0x202, &d);
    s.title = "PPSA12345"; s.language = DE;
    if (argc > 1) { printf("%d\n", menu_start(s)); fflush(stdout); Sleep(INFINITE); }
    check(has(ask("GET /"), "200 OK") && has(ask("GET /"), "const LANGS={") && !has(ask("GET /"), "/*LANGS*/"), "the page with all words");
    for (int i = 1; i < int(scene::ThemeCount); i++) check(has(ask(std::string("GET /theme/") + scene::theme_names[i] + ".jpg"), "image/jpeg"), scene::theme_names[i]);
    check(has(ask("GET /state"), "\"shown\":\"de\"") && has(ask("GET /state"), "\"theme\":\"sterne\""), "language of the console");
    check(has(ask("GET /state", "", "evil.example"), "403") && has(ask("POST /set/oled/ja", ""), "403") && !s.settings.oled && !s.changed, "other web sites cannot get in");
    check(has(ask("POST /set/oled/ja"), "\"oled\":true") && s.changed, "OLED mode on");
    check(has(ask("POST /set/thema/polarlicht"), "\"theme\":\"polarlicht\"") && has(ask("POST /set/thema/nix"), "400") && s.settings.theme == scene::Aurora, "theme, but not an unknown one");
    check(has(ask("POST /set/minuten/30"), "\"minutes\":30") && has(ask("POST /set/uhr/nein"), "\"clock\":0") && has(ask("POST /set/helligkeit/50"), "\"brightness\":50"), "time, clock, brightness");
    check(has(ask("POST /set/sprache/fr"), "\"shown\":\"fr\"") && has(ask("POST /set/sprache/auto"), "\"shown\":\"de\""), "language and back to automatic");
    check(has(ask("POST /set/spiel/nie"), "\"skipped\":true") && s.settings.skip.size() == 1 && has(ask("POST /set/spiel/erlaubt"), "\"skipped\":false") && s.settings.skip.empty(), "never in this game, and back");
    ask("POST /preview"); check(s.preview, "preview");
    s.preview = false; s.title = ""; ask("POST /preview"); check(s.preview && has(ask("POST /set/spiel/nie"), "400"), "a preview without a game, but no exception for it");
    check(has(ask("POST /set/home/nein"), "\"home\":false") && has(ask("POST /set/home/ja"), "\"home\":true") && has(ask("POST /set/stumm/ja"), "\"quiet\":true"), "home menu and sound");
    check(has(ask("POST /tile/add", ""), "403") && s.tile == NoTile, "no tile for other web sites");
    check(has(ask("POST /tile/add"), "\"tile\":2") && s.tile_wish == 1 && has(ask("POST /tile/remove"), "\"tile\":2") && s.tile_wish == 1, "add the tile, one change at a time");
    s.tile = HasTile; s.tile_wish = 0; ask("POST /tile/add"); check(!s.tile_wish && has(ask("POST /tile/remove"), "\"tile\":2") && s.tile_wish == 2, "remove it again");
    check(has(ask("GET /icon512.png"), "image/png") && has(tile_json(9320), "\"titleId\":\"SCRV00001\"") && has(tile_json(9320), "Bildschirmschoner"), "icon and description of the tile");
    if (FILE *f = fopen("build/host/param.json", "wb")) { fputs(tile_json(9320).c_str(), f); fclose(f); }
    check(has(ask("GET /../secret"), "404") && has(menu_answer(s, "x\r\n\r\n", 9320), "403"), "nonsense");
    int all = 0;
    for (const auto &row : sayings) for (const char *w : row) all += w && *w && !strchr(w, '"') && !strchr(w, '\\');
    check(all == int(SayingCount) * int(LanguageCount), "every notification in every language");
    const std::string n = menu_notice(sayings[Name][FR], "x", "y", 9320);
    check(has(n, "http%3A%2F%2F127.0.0.1%3A9320%2F") && std::count(n.begin(), n.end(), '{') == std::count(n.begin(), n.end(), '}'), "notification with the way to the menu");
    printf("%s\n", bad ? "FAILED" : "PASSED");
    return bad != 0;
}
