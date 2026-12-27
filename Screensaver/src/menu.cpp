// SPDX-License-Identifier: GPL-3.0-or-later
#include "menu.h"
#include "assets.h"
#include <cctype>
#include <chrono>
#include <cstdint>
#include <ctime>
#include <thread>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#define MSG_NOSIGNAL 0
static void sock_close(int fd) { closesocket((SOCKET)fd); }
static void limit(int fd) { DWORD ms = 3000; setsockopt((SOCKET)fd, SOL_SOCKET, SO_RCVTIMEO, (char *)&ms, sizeof ms); setsockopt((SOCKET)fd, SOL_SOCKET, SO_SNDTIMEO, (char *)&ms, sizeof ms); }
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
static void sock_close(int fd) { close(fd); }
static void limit(int fd) { timeval t{}; t.tv_sec = 3; setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof t); setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &t, sizeof t); }
#endif

static std::string quoted(const std::string &s) { // valid UTF-8 without control characters, see own.cpp
    std::string o = "\"";
    for (char c : s) { if (c == '"' || c == '\\') o += '\\'; o += c; }
    return o + '"';
}
static std::string key_text(std::uint32_t key) { char t[12]; snprintf(t, sizeof t, "%08x", (unsigned)key); return t; }
static const OwnEntry *find_own(const Shared &s, const std::string &key) { for (const auto &e : s.own) if (key_text(e.key) == key) return &e; return nullptr; }
static std::string state_json(const Shared &s) { // the other texts in it are from fixed lists or checked title ids
    const Settings &o = s.settings;
    bool skipped = false;
    for (const auto &id : o.skip) skipped |= id == s.title;
    char minutes[32];
    snprintf(minutes, sizeof minutes, "%g", o.minutes);
    const auto yes = [](bool b) { return std::string(b ? "true" : "false"); };
    std::string own, chosen;
    for (const OwnEntry &e : s.own) {
        const bool on = o.theme == scene::Own && o.own == e.folder;
        own += (own.empty() ? "" : ",") + ("{\"key\":\"" + key_text(e.key)) + "\",\"name\":" + quoted(e.name) + ",\"line\":" + std::to_string(e.line) + ",\"version\":" + std::to_string(e.version) + ",\"unread\":" + quoted(on ? s.own_unread : "") + "}";
        if (on) chosen = key_text(e.key);
    }
    return "{\"minutes\":" + std::string(minutes) + ",\"theme\":\"" + (o.theme == scene::Own ? "own/" + chosen : theme_text(o)) + "\",\"own\":[" + own + "],\"own_state\":" + std::to_string(o.theme == scene::Own ? s.own_state : 0) + ",\"clock\":" + std::to_string(o.clock) + ",\"brightness\":" + std::to_string(o.brightness) + ",\"oled\":" + yes(o.oled) +
           ",\"videos\":" + yes(o.videos) + ",\"home\":" + yes(o.home) + ",\"quiet\":" + yes(o.quiet) + ",\"language\":\"" + o.language + "\",\"shown\":\"" + language_codes[s.spoken()] + "\",\"title\":\"" + (title_id(s.title) ? s.title : "") + "\",\"skipped\":" + yes(skipped) + ",\"tile\":" + std::to_string(s.tile) + "}";
}
static std::string answer(const char *status, const char *type, const std::string &body, const char *cache = "no-store") {
    return std::string("HTTP/1.1 ") + status + "\r\nContent-Type: " + type + "\r\nCache-Control: " + cache +
           "\r\nX-Content-Type-Options: nosniff\r\nConnection: close\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body;
}
static std::string header(const std::string &head, const char *name) { // name in small letters
    for (size_t at = head.find("\r\n"); at != std::string::npos && at + 2 < head.size();) {
        const size_t start = at + 2, end = head.find("\r\n", start), colon = head.find(':', start);
        if (end == std::string::npos || end == start) break;
        if (colon < end) {
            std::string key = head.substr(start, colon - start);
            for (char &c : key) if (c >= 'A' && c <= 'Z') c = char(c + 32);
            if (key == name) return trim(head.substr(colon + 1, end - colon - 1));
        }
        at = end;
    }
    return "";
}
#ifdef TRACE // only in "build.sh trace": the page measures itself on the console
static const char tracer[] = R"(<script>{const q=[],say=t=>q.push(t.replace(/[^A-Za-z0-9 .,:_/()=-]/g,"_").replace(/ /g,"+"));
setInterval(()=>{if(q.length)fetch("/trace?"+q.splice(0,3).join(";").slice(0,470)).catch(()=>{})},700);
say("window "+innerWidth+"x"+innerHeight+" x"+devicePixelRatio+" card "+(innerWidth<=900));say("agent "+navigator.userAgent);
addEventListener("error",e=>say("ERROR "+e.message+" line "+e.lineno));
let n=0,last=0,worst=0,from=performance.now(),round=0;
const frame=t=>{if(last)worst=Math.max(worst,t-last);last=t;n++;const d=t-from;if(d>5000){say("fps "+(n*1000/d).toFixed(1)+" longest "+worst.toFixed(0)+" ms drift "+(round%4!==3)+" "+tab+" "+(S&&S.theme));round++;$("sky").style.animation=round%4===3?"none":"";n=0;worst=0;from=t}requestAnimationFrame(frame)};requestAnimationFrame(frame);
let asked=0;for(const w of ["keydown","click","wheel"])addEventListener(w,e=>{asked=performance.now();say(w+" "+(e.key||"")+" "+(e.keyCode||"")+" on "+(document.activeElement.dataset.t||document.activeElement.dataset.id||document.activeElement.id||document.activeElement.tagName))},true);
let moves=0;addEventListener("mousemove",()=>{if(moves++%60===0)say("pointer moves")});
new MutationObserver(()=>{if(asked){say("picture after "+(performance.now()-asked).toFixed(0)+" ms");asked=0}}).observe($("sky"),{subtree:true,attributes:true,attributeFilter:["class"]});
setTimeout(()=>say("loaded after "+performance.now().toFixed(0)+" ms, state "+!!S+", pads "+[...(navigator.getGamepads?navigator.getGamepads():[])].filter(x=>x).length),1500)}</script>)";
#endif
std::string menu_answer(Shared &shared, const std::string &head, int port) {
    const std::string host = header(head, "host"), p = std::to_string(port);
    // Another name could be a web site that points its own name at the console
    if (host != "127.0.0.1:" + p && host != "localhost:" + p) return answer("403 Forbidden", "text/plain", "");
    const size_t a = head.find(' '), b = a == std::string::npos ? a : head.find(' ', a + 1);
    if (b == std::string::npos) return answer("400 Bad Request", "text/plain", "");
    const std::string method = head.substr(0, a);
    std::string path = head.substr(a + 1, b - a - 1);
#ifdef TRACE
    if (method == "GET" && path.rfind("/trace?", 0) == 0) {
        std::string t = path.substr(7, 900);
        for (char &c : t) if (c == '+') c = ' '; else if (c < 33 || c > 126) c = '_';
        std::lock_guard g(shared.lock);
        if (shared.trace.size() < 200) shared.trace.push_back(t);
        return answer("200 OK", "text/plain", "");
    }
#endif
    path = path.substr(0, path.find('?'));
    if (method == "GET") {
        if (path == "/state") { std::lock_guard g(shared.lock); return answer("200 OK", "application/json", state_json(shared)); }
        if (path.size() == 17 && path.rfind("/own/", 0) == 0 && path.substr(13) == ".jpg") {
            std::lock_guard g(shared.lock);
            if (const OwnEntry *e = find_own(shared, path.substr(5, 8))) return answer("200 OK", "image/jpeg", e->thumb);
        }
        for (unsigned i = 0; i < web_asset_count; i++) {
            const Asset &w = web_assets[i];
            if (path == w.name && path == "/") { std::lock_guard g(shared.lock); shared.opened++; }
#ifdef TRACE
            if (path == w.name && path == "/") return answer("200 OK", w.type, std::string((const char *)w.data, w.size) + tracer);
#endif
            if (path == w.name) return answer("200 OK", w.type, std::string((const char *)w.data, w.size), path == "/" ? "no-store" : "max-age=86400");
        }
        return answer("404 Not Found", "text/plain", "");
    }
    // A header of our own: no other web page can send it
    if (method != "POST" || header(head, "x-screensaver") != "1") return answer("403 Forbidden", "text/plain", "");
    std::lock_guard g(shared.lock);
    if (path == "/preview") { shared.preview = true; return answer("200 OK", "application/json", state_json(shared)); }
    if (path.rfind("/own/", 0) == 0) {
        const OwnEntry *e = find_own(shared, path.substr(5, 8));
        if (!e || (path.size() != 13 && path.substr(13) != "/remove")) return answer("404 Not Found", "text/plain", "");
        if (path.size() == 13) { shared.settings.theme = scene::Own; shared.settings.own = e->folder; shared.own_state = Shared::OwnWorking; shared.own_unread.clear(); }
        else { shared.own_remove = e->folder; if (shared.settings.theme == scene::Own && shared.settings.own == e->folder) shared.settings.theme = scene::Stars; shared.own.erase(shared.own.begin() + (e - shared.own.data())); }
        shared.changed = true;
        return answer("200 OK", "application/json", state_json(shared));
    }
    if (path == "/tile/add" || path == "/tile/remove") {
        const bool add = path == "/tile/add";
        if (shared.tile != TileBusy && add != (shared.tile == HasTile)) { shared.tile = TileBusy; shared.tile_wish = add ? 1 : 2; }
        return answer("200 OK", "application/json", state_json(shared));
    }
    const size_t slash = path.rfind("/set/", 0) == 0 ? path.find('/', 5) : std::string::npos;
    if (slash == std::string::npos) return answer("404 Not Found", "text/plain", "");
    const std::string key = path.substr(5, slash - 5), value = path.substr(slash + 1);
    bool ok = false;
    if (key == "game" && title_id(shared.title)) {
        auto &skip = shared.settings.skip;
        for (size_t i = skip.size(); i--;) if (skip[i] == shared.title) skip.erase(skip.begin() + long(i));
        if (value == "never") skip.push_back(shared.title);
        ok = value == "never" || value == "allowed";
    } else if (key != "never_in") ok = set(shared.settings, key, value);
    if (!ok) return answer("400 Bad Request", "text/plain", "");
    shared.changed = true;
    return answer("200 OK", "application/json", state_json(shared));
}

bool menu_start(Shared &shared, int port) {
    const int server = (int)socket(AF_INET, SOCK_STREAM, 0);
    if (server < 0) return false;
    int yes = 1;
#ifndef _WIN32
    setsockopt(server, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
#endif
    (void)yes;
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(uint16_t(port));
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); // never from the network
    if (bind(server, (sockaddr *)&a, sizeof a) || listen(server, 16)) { sock_close(server); return false; }
    std::thread([&shared, server, port] {
        for (;;) {
            const int fd = (int)accept(server, nullptr, nullptr);
            if (fd < 0) { std::this_thread::sleep_for(std::chrono::milliseconds(200)); continue; }
            limit(fd);
            std::string head;
            char b[2048];
            while (head.find("\r\n\r\n") == std::string::npos && head.size() < 16384) {
                const int n = (int)recv(fd, b, sizeof b, 0);
                if (n <= 0) break;
                head.append(b, size_t(n));
            }
            const std::string out = head.find("\r\n\r\n") == std::string::npos ? "" : menu_answer(shared, head, port);
            for (size_t at = 0; at < out.size();) {
                const int n = (int)send(fd, out.data() + at, int(out.size() - at), MSG_NOSIGNAL);
                if (n <= 0) break;
                at += size_t(n);
            }
            sock_close(fd);
        }
    }).detach();
    return true;
}

// The deep link and the layout of the notification come from BrowserPS5 (poc/browser/side_card.c, GPL-3.0) and XPS5, by way
// of YT Music. The menu opens as a card in the Control Center, next to the running game.
static std::string percent(const std::string &in) {
    std::string o;
    for (unsigned char c : in) {
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') o += char(c);
        else { char b[4]; snprintf(b, sizeof b, "%%%02X", c); o += b; }
    }
    return o;
}
std::string menu_notice(const std::string &title, const std::string &text, const std::string &button, int port) { // the texts are ours: nothing in them needs escaping
    const std::string home = "http://127.0.0.1:" + std::to_string(port) + "/";
    const std::string link = "pscontrolcenter:main?target=action-card&type=ActionCardWebBrowser&mode=selected&anchor=" + percent("{\"vertical\":\"center\",\"horizontal\":\"center\"}") + "&param=" +
                             percent("{\"url\":\"" + home + "\",\"userAgent\":\"\",\"enableSplitScreen\":true,\"enablePinP\":true}");
    const std::string icon = "{\"type\":\"Url\",\"parameters\":{\"url\":\"" + home + "icon.png\"}}";
    const time_t now = time(nullptr);
    tm t{};
#ifdef _WIN32
    gmtime_s(&t, &now);
#else
    gmtime_r(&now, &t);
#endif
    char when[40];
    strftime(when, sizeof when, "%Y-%m-%dT%H:%M:%S.000Z", &t);
    return "{\"rawData\":{\"viewTemplateType\":\"InteractiveToastTemplateB\",\"channelType\":\"Downloads\",\"useCaseId\":\"IDC\",\"toastOverwriteType\":\"Always\",\"isImmediate\":true,\"priority\":100,\"viewData\":{\"icon\":" +
           icon + ",\"message\":{\"body\":\"" + title + "\"},\"subMessage\":{\"body\":\"" + text + "\"},\"actions\":[{\"actionName\":\"" + button +
           "\",\"actionType\":\"DeepLink\",\"defaultFocus\":true,\"parameters\":{\"actionUrl\":\"" + link + "\"}}]},\"platformViews\":{\"previewDisabled\":{\"viewData\":{\"icon\":" + icon + ",\"message\":{\"body\":\"" + title +
           "\"}}}}},\"createdDateTime\":\"" + when + "\",\"localNotificationId\":\"" + std::to_string((long long)now) + "\"}";
}
