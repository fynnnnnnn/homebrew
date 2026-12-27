// SPDX-License-Identifier: GPL-3.0-or-later
// Settings, and the decision when the black screen comes and goes. No console code, so the PC can test it.
#pragma once
#include "lang.h"
#include "scene.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

struct Settings {
    double minutes = 10; // 0: off
    int theme = scene::Stars, clock = 24, brightness = 100; // clock: 0, 12 or 24
    bool oled = false, videos = false, home = true, quiet = false; // home: also without a game. quiet: no sound meanwhile
    std::string language; // empty: like the console
    std::vector<std::string> skip; // title ids
};
constexpr int kChanging = 100; // theme: another one each time

inline std::string trim(const std::string &s) {
    const auto a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
inline std::string theme_text(int theme) { return theme == kChanging ? "wechselnd" : scene::theme_names[theme]; }
inline bool title_id(const std::string &s) {
    if (s.size() != 9) return false;
    for (int i = 0; i < 9; i++) if (i < 4 ? s[i] < 'A' || s[i] > 'Z' : s[i] < '0' || s[i] > '9') return false;
    return true;
}
// One line of the settings file, or one click in the menu. false: makes no sense, nothing changed
inline bool set(Settings &s, const std::string &key, std::string value) {
    const bool yes = value == "ja", no = value == "nein";
    if (key == "minuten") {
        for (char &c : value) if (c == ',') c = '.';
        char *rest;
        const double v = strtod(value.c_str(), &rest);
        if (value.empty() || *rest || !(v >= 0 && v <= 1440)) return false;
        s.minutes = v > 0 && v < 0.1 ? 0.1 : v;
    } else if (key == "thema") {
        for (int i = 0; i < int(scene::ThemeCount); i++) if (value == scene::theme_names[i]) { s.theme = i; return true; }
        if (value != "wechselnd") return false;
        s.theme = kChanging;
    } else if (key == "uhr") {
        if (yes || value == "24") s.clock = 24; else if (value == "12") s.clock = 12; else if (no) s.clock = 0; else return false;
    } else if (key == "helligkeit") {
        char *rest;
        const long v = strtol(value.c_str(), &rest, 10);
        if (value.empty() || *rest || v < 5 || v > 100) return false;
        s.brightness = int(v);
    } else if (key == "oled") { if (!yes && !no) return false; s.oled = yes; }
    else if (key == "videos") { if (!yes && !no) return false; s.videos = yes; }
    else if (key == "home") { if (!yes && !no) return false; s.home = yes; }
    else if (key == "stumm") { if (!yes && !no) return false; s.quiet = yes; }
    else if (key == "sprache") {
        if (value == "auto") value = "";
        if (!value.empty() && find_language(value) < 0) return false;
        s.language = value;
    } else if (key == "nicht_bei") {
        s.skip.clear();
        value += ',';
        for (size_t i = 0, j; (j = value.find(',', i)) != std::string::npos; i = j + 1) {
            const std::string id = trim(value.substr(i, j - i));
            if (title_id(id)) s.skip.push_back(id);
        }
    } else return false;
    return true;
}
inline Settings parse_settings(const std::string &text) { // what is missing or makes no sense keeps its default
    Settings s;
    for (size_t at = 0; at < text.size();) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = trim(text.substr(at, end - at));
        at = end + 1;
        if (line.rfind("\xef\xbb\xbf", 0) == 0) line = trim(line.substr(3)); // Windows editors put this at the start
        const size_t equal = line.find('=');
        if (!line.empty() && line[0] != '#' && equal != std::string::npos) set(s, trim(line.substr(0, equal)), trim(line.substr(equal + 1)));
    }
    return s;
}
inline std::string settings_text(const Settings &s) { // the menu writes this
    char minutes[32];
    snprintf(minutes, sizeof minutes, "%g", s.minutes);
    std::string skip;
    for (const auto &id : s.skip) skip += (skip.empty() ? "" : ", ") + id;
    return "# Bildschirmschoner für die PS5. Am einfachsten im Menü ändern. Änderungen hier gelten nach ein paar Sekunden.\n"
           "\n# Nach so vielen Minuten ohne Eingabe geht er an (0 = aus, höchstens 1440)\nminuten = " + std::string(minutes) +
           "\n\n# uhr, sterne, schnee, regen, gluehwuermchen, polarlicht, glut oder wechselnd\nthema = " + theme_text(s.theme) +
           "\n\n# Uhrzeit: 24, 12 oder nein\nuhr = " + (s.clock ? std::to_string(s.clock) : "nein") +
           "\n\n# 5 bis 100 Prozent\nhelligkeit = " + std::to_string(s.brightness) +
           "\n\n# Schont OLED-Fernseher: höchstens halbe Helligkeit, die Uhr wandert öfter, nach 20 Minuten ganz schwarz\noled = " + (s.oled ? "ja" : "nein") +
           "\n\n# Auch im Home-Menü angehen, ohne Spiel\nhome = " + (s.home ? "ja" : "nein") +
           "\n\n# Den Ton der PS5 so lange ausschalten. Spielt YT Music gerade, bleibt er an\nstumm = " + (s.quiet ? "ja" : "nein") +
           "\n\n# Auch bei Video-Apps angehen\nvideos = " + (s.videos ? "ja" : "nein") +
           "\n\n# Bei diesen Spielen nie angehen, mit Komma getrennt, zum Beispiel: PPSA12345, CUSA12345\nnicht_bei = " + skip +
           "\n\n# auto (wie die PS5), de, en, es, pt, fr, it, pl oder tr\nsprache = " + (s.language.empty() ? "auto" : s.language) + "\n";
}
// category: applicationCategoryType of a PS5 title, or -1 if unknown; sfo: CATEGORY of a PS4 title
inline bool is_video_app(long category, const std::string &sfo) { return category >= 65536 || (sfo.size() > 2 && sfo.compare(0, 2, "gd") == 0); }
inline bool allowed(const Settings &s, const std::string &title, bool video) {
    for (const auto &id : s.skip) if (id == title) return false;
    return s.videos || !video;
}

// Where we are: the number of the app in front, kHome in the home menu and other parts of the system, 0 if there is nothing to cover.
// home: what the interface says. The app may still be open behind the home menu
constexpr int kHome = -1;
inline int place(bool home, int app) { return home ? kHome : app > 0 ? app : 0; }
inline int music_state(const std::string &answer) { // of YT Music: 1 plays, 0 paused, -1 no answer
    return answer.find("\"paused\":false") != std::string::npos ? 1 : answer.find("\"paused\":true") != std::string::npos ? 0 : -1;
}

struct Automatic {
    enum Action { None, Show, Hide };
    double last_input = 0, previous = 0, not_before = 0;
    int app = 0; // see place()
    // input: something was pressed since the last call. ready: a controller can be read, so it can be ended again
    Action step(double t, bool input, int now_app, bool may, bool ready, bool on_screen, double minutes) {
        if (t - previous > 5) input = true; // the console was in rest mode
        previous = t;
        if (now_app != app) { app = now_app; input = true; } // the time starts with the game
        if (input) last_input = t;
        const bool wanted = app && may && ready && minutes > 0;
        if (on_screen) return input || !wanted ? Hide : None;
        return wanted && t - last_input >= minutes * 60 && t >= not_before ? Show : None;
    }
};
