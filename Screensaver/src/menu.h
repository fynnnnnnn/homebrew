// SPDX-License-Identifier: GPL-3.0-or-later
// The settings menu: a small web server that only the console itself can reach. It shares the settings with the payload.
#pragma once
#include "saver.h"
#include <mutex>

enum Tile { NoTile, HasTile, TileBusy, TileFailed };
struct Shared {
    std::mutex lock;
    Settings settings;
    int language = EN;       // of the console
    std::string title;       // the open game or app, empty: none
    bool changed = false;    // by the menu; the payload saves it
    bool preview = false;    // wanted by the menu
    int tile = 0;            // on the home screen, see Tile
    int tile_wish = 0;       // of the menu: 1 add, 2 remove
    enum OwnState { OwnReady, OwnWorking, OwnFailed };
    std::vector<OwnEntry> own;  // the user's themes
    int own_state = OwnReady;   // of the chosen one
    std::string own_unread;     // a picture in it that cannot be read
    std::string own_remove;     // wanted by the menu: the folder
    int opened = 0;          // how often the page was loaded, for the log
#ifdef TRACE
    std::vector<std::string> trace; // what the page has measured, for the log
#endif
    int spoken() const { const int l = find_language(settings.language); return l < 0 ? language : l; } // with the lock held
};
constexpr int kMenuPort = 9320;
bool menu_start(Shared &shared, int port = kMenuPort); // its own thread
std::string menu_answer(Shared &shared, const std::string &head, int port); // one request, for the tests
std::string menu_notice(const std::string &title, const std::string &text, const std::string &button, int port); // JSON for sceNotificationSend
