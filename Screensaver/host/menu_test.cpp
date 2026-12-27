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
    if (argc > 1) { // with the themes in build/host/themes, if there are any
        for (OwnEntry &e : s.own = own_list("build/host/themes")) e.thumb = own_thumb("build/host/themes/" + e.folder);
        printf("%d\n", menu_start(s)); fflush(stdout); Sleep(INFINITE); }
    check(has(ask("GET /"), "200 OK") && has(ask("GET /"), "const LANGS={") && !has(ask("GET /"), "/*LANGS*/"), "the page with all words");
    for (int i = 1; i < int(scene::ThemeCount); i++) check(has(ask(std::string("GET /theme/") + scene::theme_names[i] + ".jpg"), "image/jpeg") && has(ask(std::string("GET /big/") + scene::theme_names[i] + ".jpg"), "image/jpeg"), scene::theme_names[i]);
    check(has(ask("GET /state"), "\"shown\":\"de\"") && has(ask("GET /state"), "\"theme\":\"stars\""), "language of the console");
    check(has(ask("GET /state", "", "evil.example"), "403") && has(ask("POST /set/oled/yes", ""), "403") && !s.settings.oled && !s.changed, "other web sites cannot get in");
    check(has(ask("POST /set/oled/yes"), "\"oled\":true") && s.changed, "OLED mode on");
    check(has(ask("POST /set/theme/aurora"), "\"theme\":\"aurora\"") && has(ask("POST /set/theme/nix"), "400") && s.settings.theme == scene::Aurora, "theme, but not an unknown one");
    check(has(ask("POST /set/minutes/30"), "\"minutes\":30") && has(ask("POST /set/clock/no"), "\"clock\":0") && has(ask("POST /set/brightness/50"), "\"brightness\":50"), "time, clock, brightness");
    check(has(ask("POST /set/language/fr"), "\"shown\":\"fr\"") && has(ask("POST /set/language/auto"), "\"shown\":\"de\""), "language and back to automatic");
    check(has(ask("POST /set/game/never"), "\"skipped\":true") && s.settings.skip.size() == 1 && has(ask("POST /set/game/allowed"), "\"skipped\":false") && s.settings.skip.empty(), "never in this game, and back");
    ask("POST /preview"); check(s.preview, "preview");
    s.preview = false; s.title = ""; ask("POST /preview"); check(s.preview && has(ask("POST /set/game/never"), "400"), "a preview without a game, but no exception for it");
    check(has(ask("POST /set/home/no"), "\"home\":false") && has(ask("POST /set/home/yes"), "\"home\":true") && has(ask("POST /set/mute/yes"), "\"quiet\":true"), "home menu and sound");
    check(has(ask("POST /tile/add", ""), "403") && s.tile == NoTile, "no tile for other web sites");
    check(has(ask("POST /tile/add"), "\"tile\":2") && s.tile_wish == 1 && has(ask("POST /tile/remove"), "\"tile\":2") && s.tile_wish == 1, "add the tile, one change at a time");
    s.tile = HasTile; s.tile_wish = 0; ask("POST /tile/add"); check(!s.tile_wish && has(ask("POST /tile/remove"), "\"tile\":2") && s.tile_wish == 2, "remove it again");
    check(has(ask("GET /icon512.png"), "image/png") && has(tile_json(9320), "\"titleId\":\"SCRV00001\"") && has(tile_json(9320), "Bildschirmschoner"), "icon and description of the tile");
    if (FILE *f = fopen("build/host/param.json", "wb")) { fputs(tile_json(9320).c_str(), f); fclose(f); }
    s.own = {OwnEntry(), OwnEntry()};
    s.own[0].folder = "Mein \"Urlaub\""; s.own[0].name = "A \"\\<b>"; s.own[0].key = 0x1a2b; s.own[0].line = 4; s.own[0].thumb = "JPEG"; s.own[1].folder = s.own[1].name = "B"; s.own[1].key = 0x99;
    check(has(ask("GET /state"), "\"name\":\"A \\\"\\\\<b>\"") && has(ask("GET /own/00001a2b.jpg?77"), "JPEG") && has(ask("GET /own/00001a2c.jpg"), "404"), "themes of the user, with difficult names");
    check(has(ask("POST /own/00001a2b"), "\"theme\":\"own/00001a2b\"") && s.settings.theme == scene::Own && s.settings.own == s.own[0].folder && has(ask("GET /state"), "\"own_state\":1"), "one of them chosen");
    check(has(ask("POST /own/00001a2b", ""), "403") && has(ask("POST /own/12345678"), "404") && has(ask("POST /own/00001a2b/x"), "404") && s.own.size() == 2, "nothing for other web sites");
    check(has(ask("POST /own/00001a2b/remove"), "\"theme\":\"stars\"") && s.own_remove == "Mein \"Urlaub\"" && s.own.size() == 1 && !has(ask("GET /state"), "1a2b"), "removed, stars instead");
    check(has(ask("GET /../secret"), "404") && has(menu_answer(s, "x\r\n\r\n", 9320), "403"), "nonsense");
    int all = 0;
    for (const auto &row : sayings) for (const char *w : row) all += w && *w && !strchr(w, '"') && !strchr(w, '\\');
    check(all == int(SayingCount) * int(LanguageCount), "every notification in every language");
    const std::string n = menu_notice(sayings[Name][FR], "x", "y", 9320);
    check(has(n, "http%3A%2F%2F127.0.0.1%3A9320%2F") && std::count(n.begin(), n.end(), '{') == std::count(n.begin(), n.end(), '}'), "notification with the way to the menu");
    printf("%s\n", bad ? "FAILED" : "PASSED");
    return bad != 0;
}
