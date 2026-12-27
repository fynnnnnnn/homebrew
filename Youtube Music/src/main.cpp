// SPDX-License-Identifier: GPL-3.0-or-later
// YT Music for PS5 (.elf, no kstuff / ShadowMount needed): web server, control, start and exit.
#include "access.h"
#include "account.h"
#include "audio_out.h"
#include "homeapp.h"
#include "lang.h"
#include "catalog.h"
#include "covers.h"
#include "sidecard.h"
#include "net_compat.h"
#include "netcheck.h"
#include "player.h"
#include "yt/log.hpp"
#include "third_party/yyjson/yyjson.h"
#include "web_ui.gen.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <curl/curl.h>
#include <cstring>
#include <mutex>
#include <thread>
#ifndef VI_YTM_HOST
#include <ps5/kernel.h>
#endif

namespace {
constexpr int kHttpPort = 9301, kControlPort = 9318; // control only over 127.0.0.1
constexpr const char *kVersion = "1.6.1";
#ifdef VI_YTM_HOST
const std::string kData = "ytmusic-data";
#else
const std::string kData = "/data/ytmusic";
#endif
std::mutex info_mutex;
std::string audio_info, net_problem;
bool audio_ok = false;
std::atomic<int> clients{0}, card_opened{0}, icon_loaded{0}, console_clicks{0};
std::string script_error; // last error of the page, under info_mutex
std::atomic<int> card_state{0}; // 0 not yet, 1 sent, -1 not available
bool send_card(const std::string &text) { const bool ok = card_notice(text, kHttpPort); card_state = ok ? 1 : -1; return ok; }

void wait_ms(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

int open_socket(int type, int port, bool loopback) {
#ifdef VI_YTM_HOST
    loopback = true; // PC test: not visible on the network
#endif
    const int fd = (int)socket(AF_INET, type, 0);
    if (fd < 0) return -1;
#ifndef _WIN32 // on Windows this would allow two servers on the same port
    int yes = 1;
    if (type == SOCK_STREAM) setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
#endif
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons((unsigned short)port);
    a.sin_addr.s_addr = htonl(loopback ? INADDR_LOOPBACK : INADDR_ANY);
    if (bind(fd, (sockaddr *)&a, sizeof a)) { sock_close(fd); return -1; }
    return fd;
}
// The console's address on the home network: a "connected" UDP socket reveals it, nothing is sent.
std::string lan_ip() {
    const int s = (int)socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0) return {};
    sockaddr_in a{}, me{};
    a.sin_family = AF_INET;
    a.sin_port = htons(53);
    a.sin_addr.s_addr = htonl(0x08080808);
    socklen_compat n = sizeof me;
    char text[INET_ADDRSTRLEN] = "";
    if (!connect(s, (sockaddr *)&a, sizeof a) && !getsockname(s, (sockaddr *)&me, &n) && me.sin_addr.s_addr) inet_ntop(AF_INET, &me.sin_addr, text, sizeof text);
    sock_close(s);
    return text;
}
bool send_all(int fd, const char *p, size_t n) {
    while (n) {
        const auto k = send(fd, p, n, MSG_NOSIGNAL);
        if (k <= 0) return false;
        p += k; n -= size_t(k);
    }
    return true;
}
void reply(int fd, int code, const char *type, const std::string &body, const char *cache = "no-store", const std::string &extra = "") {
    const std::string h = "HTTP/1.1 " + std::to_string(code) + (code == 200 ? " OK" : " Error") + "\r\nContent-Type: " + type + "\r\nContent-Length: " + std::to_string(body.size()) +
        "\r\nConnection: close\r\nCache-Control: " + cache + "\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\n" + extra + "\r\n";
    if (send_all(fd, h.data(), h.size())) send_all(fd, body.data(), body.size());
}
constexpr const char *kJson = "application/json; charset=utf-8", *kHtml = "text/html; charset=utf-8";

std::string url_decode(const std::string &s) {
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '+') o += ' ';
        else if (s[i] == '%' && i + 2 < s.size() && isxdigit((unsigned char)s[i + 1]) && isxdigit((unsigned char)s[i + 2])) { o += char(strtol(s.substr(i + 1, 2).c_str(), nullptr, 16)); i += 2; }
        else o += s[i];
    }
    return o;
}
std::string query(const std::string &path, const std::string &name, size_t most) { // the value from ?a=..&b=..
    size_t p = path.find('?');
    while (p != std::string::npos) {
        const size_t end = path.find('&', ++p), eq = path.find('=', p);
        if (eq != std::string::npos && eq < end && path.compare(p, eq - p, name) == 0)
            return url_decode(path.substr(eq + 1, end == std::string::npos ? end : end - eq - 1)).substr(0, most);
        p = end;
    }
    return {};
}
// Puts a list into the queue, from index on. If it is still loading, the rest follows.
// clicked: the song the page showed at index. The list may have changed since, so this song counts, not the number.
bool play_list(const std::string &id, size_t index, bool shuffled, const Track &clicked) {
    ListState st;
    if (id.empty()) return false;
    for (int i = 0; i < 80; i++) { // started directly, without opening its page: wait for the first songs
        if (!list_state(id, st)) list_json(id, 0, false);
        else if (st.done || (st.tracks.size() > index && (clicked.id.empty() || st.tracks[index].id == clicked.id))) break;
        wait_ms(150);
    }
    if (st.tracks.empty()) return false;
    if (!clicked.id.empty() && (index >= st.tracks.size() || st.tracks[index].id != clicked.id)) {
        const auto it = std::find_if(st.tracks.begin(), st.tracks.end(), [&](const Track &t) { return t.id == clicked.id; });
        index = std::min(index, st.tracks.size());
        if (it != st.tracks.end()) index = size_t(it - st.tracks.begin());
        else st.tracks.insert(st.tracks.begin() + long(index), clicked); // no longer in the list
    }
    const unsigned token = player::play(st.tracks, st.title, index, shuffled);
    if (!st.done) std::thread([id, token] {
        ListState s;
        for (int i = 0; i < 240 && list_state(id, s) && !s.done; i++) wait_ms(500);
        player::extend(token, s.tracks);
    }).detach();
    return true;
}
std::string field(yyjson_val *o, const char *k, size_t max) { const char *s = yyjson_get_str(yyjson_obj_get(o, k)); return s ? std::string(s).substr(0, max) : std::string(); }

// Error texts of the page can hold its address: that stays out of the log
std::string without_addresses(std::string s) {
    for (size_t p = 0; (p = s.find("http", p)) != std::string::npos; p += 6) {
        const size_t e = s.find_first_of(" )\n", p);
        s.replace(p, (e == std::string::npos ? s.size() : e) - p, "(page)");
    }
    return s;
}
std::string extra_status(bool console) {
    std::lock_guard<std::mutex> l(info_mutex);
    return ",\"version\":" + json_quote(kVersion) + ",\"lang\":\"" + ui_code() + "\",\"lang_set\":\"" + ui_choice() + "\",\"audio_ok\":" + (audio_ok ? "true" : "false") + ",\"audio\":" + json_quote(audio_info) +
           ",\"card\":[" + std::to_string(card_state.load()) + "," + std::to_string(icon_loaded.load()) + "," + std::to_string(card_opened.load()) + "," + std::to_string(console_clicks.load()) + "],\"tile\":" + json_quote(home_app_state()) + ",\"js\":" + json_quote(script_error) + ",\"net\":" + json_quote(net_problem) + ",\"account\":" + account_json() +
           (console ? ",\"console\":true,\"ask\":" + std::string(access_needed() ? "true" : "false") + ",\"pair\":" + json_quote(access_code()) : std::string());
}
void probe_network() { // after a search without an answer: does the DNS block YouTube? (common with jailbreak DNS)
    static std::atomic<bool> busy{false};
    if (busy.exchange(true)) return;
    std::thread([] {
        const NetCheck n = net_check();
        std::string text;
        if (n.kind == NetCheck::offline) text = L("Kein Internet: die Konsole erreicht keinen Namen im Netz.", "No Internet: the console cannot resolve any name.");
        else if (n.kind == NetCheck::dns_blocked) {
            text = L("Der DNS der Konsole blockiert YouTube: ", "The console's DNS is blocking YouTube: ");
            for (size_t i = 0; i < n.blocked.size(); i++) text += (i ? ", " : "") + n.blocked[i];
        }
        { std::lock_guard<std::mutex> l(info_mutex); net_problem = text; }
        if (!text.empty()) yt::log::line("net: %s", text.c_str());
        busy = false;
    }).detach();
}

void get(int fd, const std::string &path, bool console, bool allowed) {
    if (path == "/?card=1") { card_opened++; yt::log::line("control center card opened"); }
    if (path == "/" || path.rfind("/?", 0) == 0) return reply(fd, 200, kHtml, std::string((const char *)WEB_UI, sizeof WEB_UI));
    if (path == "/app") return reply(fd, 200, kHtml, app_page(lan_ip(), kHttpPort, console && access_needed() ? access_code() : ""));
    if (path == "/icon.png") icon_loaded++;
    if (path == "/icon.png") return reply(fd, 200, "image/png", app_icon_png());
    if (!allowed) return reply(fd, 401, "text/plain", "this device has to enter the code first");
    if (path == "/api/status") return reply(fd, 200, kJson, player::status(extra_status(console)));
    if (path == "/api/queue") return reply(fd, 200, kJson, player::queue_page());
    if (path.rfind("/api/page?", 0) == 0) return reply(fd, 200, kJson, catalog_page(query(path, "id", 160), query(path, "p", 600)));
    if (path.rfind("/api/artists?", 0) == 0) {
        const std::string id = source_id(query(path, "id", 32), "v");
        return reply(fd, 200, kJson, id.size() == 11 ? catalog_artists(id) : "[]");
    }
    if (path.rfind("/api/list?", 0) == 0) {
        const std::string id = source_id(query(path, "id", 160), "list");
        if (id.empty()) return reply(fd, 400, "text/plain", "id");
        return reply(fd, 200, kJson, list_json(id, size_t(strtoul(query(path, "from", 8).c_str(), nullptr, 10)), query(path, "reload", 1) == "1"));
    }
    if (path.rfind("/api/search?", 0) == 0) {
        bool found = false;
        const std::string q = query(path, "q", 200), j = q.empty() ? "{\"error\":\"\",\"shelves\":[]}" : catalog_search(q, query(path, "f", 12), found);
        if (!found && !q.empty()) probe_network();
        else { std::lock_guard<std::mutex> l(info_mutex); net_problem.clear(); }
        return reply(fd, 200, kJson, j);
    }
    if (path.rfind("/img?", 0) == 0) {
        const auto data = cover_get(query(path, "u", 700), atoi(query(path, "s", 4).c_str()));
        if (!data) return reply(fd, 404, "text/plain", "no picture");
        const char *type = data->compare(0, 4, "\x89PNG") == 0 ? "image/png" : data->compare(0, 4, "RIFF") == 0 ? "image/webp" : "image/jpeg";
        return reply(fd, 200, type, *data, "public, max-age=604800, immutable");
    }
    reply(fd, 404, "text/plain", "not found");
}
void post(int fd, const std::string &path, const std::string &body, bool console, bool allowed) {
    yyjson_doc *d = yyjson_read(body.data(), body.size(), 0);
    if (!d) return reply(fd, 400, "text/plain", "invalid JSON");
    yyjson_val *r = yyjson_doc_get_root(d);
    bool ok = false;
    if (path == "/api/pair") {
        std::string cookie;
        const int wait = access_pair(field(r, "code", 12), cookie);
        yyjson_doc_free(d);
        if (wait) return reply(fd, 200, kJson, "{\"ok\":false,\"wait\":" + std::to_string(std::max(0, wait)) + "}");
        return reply(fd, 200, kJson, "{\"ok\":true}", "no-store", "Set-Cookie: ytmusic=" + cookie + "; Path=/; Max-Age=34560000; HttpOnly; SameSite=Strict\r\n");
    }
    if (!allowed) { yyjson_doc_free(d); return reply(fd, 401, "text/plain", "this device has to enter the code first"); }
    if (path == "/api/access") { // only on the console itself, or a paired phone could let everyone in
        yyjson_val *ask = yyjson_obj_get(r, "ask");
        ok = console && (yyjson_is_bool(ask) ? access_need(yyjson_get_bool(ask)) : yyjson_get_bool(yyjson_obj_get(r, "forget")) && access_forget_devices());
    }
    else if (path == "/api/oops") { std::lock_guard<std::mutex> l(info_mutex); script_error = without_addresses(field(r, "text", 400)); yt::log::line("page error: %s", script_error.c_str()); ok = true; }
    else if (path == "/api/addto") {
        const std::string list = source_id(field(r, "list", 160), "list"), id = source_id(field(r, "id", 32), "v");
        std::string error;
        const bool added = !list.empty() && id.size() == 11 && account_add_to_playlist(list, id, error);
        if (added) catalog_forget_list(list);
        yyjson_doc_free(d);
        return reply(fd, 200, kJson, std::string("{\"ok\":") + (added ? "true" : "false") + ",\"error\":" + json_quote(error) + "}");
    }
    else if (path == "/api/playlist") ok = play_list(source_id(field(r, "id", 160), "list"), size_t(std::max(0, int(yyjson_get_int(yyjson_obj_get(r, "index"))))), yyjson_get_bool(yyjson_obj_get(r, "shuffle")),
        Track{source_id(field(r, "song", 32), "v"), field(r, "title", 200), field(r, "artist", 200), field(r, "length", 12)});
    else if (path == "/api/card") { ok = send_card(L("Musik auswählen und steuern", "Choose and control your music")); }
    else if (path == "/api/play") {
        const Track t{source_id(field(r, "id", 32), "v"), field(r, "title", 200), field(r, "artist", 200), field(r, "length", 12)};
        const std::string where = field(r, "where", 8);
        ok = t.id.size() == 11;
        if (ok) player::add(t, where == "next" ? player::Where::next : where == "end" ? player::Where::end : player::Where::now);
    } else if (path == "/api/action") ok = player::action(field(r, "action", 16), int(yyjson_get_int(yyjson_obj_get(r, "value"))));
    else if (path == "/api/language") {
        const std::string code = field(r, "lang", 4);
        ok = ui_choose(code.c_str());
        if (ok) {
            if (FILE *f = fopen((kData + "/language.txt").c_str(), "w")) { fputs(code.c_str(), f); fclose(f); }
            catalog_forget_all();
        }
    }
    else if (path == "/api/login") { account_login(); ok = true; }
    else if (path == "/api/logout") { account_logout(); catalog_forget_account(); ok = true; }
    yyjson_doc_free(d);
    if (ok) reply(fd, 200, kJson, "{\"ok\":true}");
    else reply(fd, 400, "text/plain", L("Ungültige Anfrage", "Invalid request"));
}
// The console's own browser: it comes from 127.x, or from the console's own network address
bool from_console(int fd, const std::string &host) {
#ifdef VI_YTM_HOST
    (void)fd; return host.rfind("127.0.0.1", 0) == 0; // PC test: any other name plays the phone
#else
    (void)host;
    sockaddr_in a{}, me{};
    socklen_compat n = sizeof a, k = sizeof me;
    if (getpeername(fd, (sockaddr *)&a, &n) || a.sin_family != AF_INET) return false;
    return ntohl(a.sin_addr.s_addr) >> 24 == 127 || (!getsockname(fd, (sockaddr *)&me, &k) && a.sin_addr.s_addr == me.sin_addr.s_addr);
#endif
}
// Only addresses of the home network may be in the Host line. Otherwise any web site could point its own name at the
// console (DNS rebinding) and then control this app from the browser of someone on the same network.
bool own_host(std::string h) {
    if (const size_t colon = h.find(':'); colon != std::string::npos) h.resize(colon);
    in_addr a;
    if (inet_pton(AF_INET, h.c_str(), &a) == 1) return true;
    if (h.empty() || h.size() > 63) return false;
    for (char c : h) if (!isalnum((unsigned char)c) && c != '-' && c != '.') return false;
    return h.find('.') == std::string::npos || (h.size() > 6 && h.compare(h.size() - 6, 6, ".local") == 0); // "localhost", "ps5", "ps5.local"
}
void serve(int fd) {
    sock_timeout(fd, 5);
    std::string raw;
    char b[2048];
    size_t end;
    while ((end = raw.find("\r\n\r\n")) == std::string::npos) {
        const auto n = recv(fd, b, sizeof b, 0);
        if (n <= 0 || raw.size() + size_t(n) > 16384) return;
        raw.append(b, size_t(n));
    }
    const size_t line = raw.find("\r\n"), a = raw.find(' '), z = a == std::string::npos ? a : raw.find(' ', a + 1);
    if (z == std::string::npos || z > line) return;
    const std::string method = raw.substr(0, a), path = raw.substr(a + 1, z - a - 1);
    size_t length = 0;
    std::string host, cookies;
    bool own = false; // our own header: other web sites cannot remote-control the console this way
    for (size_t p = line + 2; p < end;) {
        const size_t e = raw.find("\r\n", p);
        std::string h = raw.substr(p, e - p);
        for (size_t i = 0; i < h.size() && h[i] != ':'; i++) h[i] = char(tolower((unsigned char)h[i]));
        if (h.rfind("content-length:", 0) == 0) length = size_t(strtoul(h.c_str() + 15, nullptr, 10));
        if (h.rfind("x-ytmusic:", 0) == 0) own = true;
        if (h.rfind("cookie:", 0) == 0) cookies += h.substr(7) + ";";
        if (h.rfind("host:", 0) == 0) { host = h.substr(5); host.erase(0, host.find_first_not_of(" \t")); for (char &c : host) c = char(tolower((unsigned char)c)); }
        p = e + 2;
    }
    const bool known_host = own_host(host), console = known_host && from_console(fd, host), allowed = console || access_allowed(cookies);
    if (method == "GET") return known_host ? get(fd, path, console, allowed) : reply(fd, 403, "text/plain", "unknown host name, use the console's IP address");
    if (method != "POST") return reply(fd, 405, "text/plain", "method not allowed");
    if (length > 8192) return reply(fd, 413, "text/plain", "too large");
    std::string body = raw.substr(end + 4);
    while (body.size() < length) {
        const auto n = recv(fd, b, sizeof b, 0);
        if (n <= 0) return;
        body.append(b, size_t(n));
    }
    body.resize(length);
    if (!own || !known_host) return reply(fd, 403, "text/plain", "header required"); // only after reading everything, or the answer gets lost
    if (console) console_clicks++;
    post(fd, path, body, console, allowed);
}

void control(int fd) { // a newer copy asks this one to leave, so sending the payload again replaces the old version
    for (;;) {
        char b[16];
        const auto n = recvfrom(fd, b, sizeof b, 0, nullptr, nullptr);
        if (n != 4 || memcmp(b, "quit", 4)) { if (n < 0) wait_ms(100); continue; }
        yt::log::line("quit: a newer copy takes over");
        player::save_now();
        audio_shutdown();
        _exit(0);
    }
}
int take_over() {
    int fd = open_socket(SOCK_DGRAM, kControlPort, true);
    if (fd >= 0) return fd;
    const int s = (int)socket(AF_INET, SOCK_DGRAM, 0);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(kControlPort);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    for (int i = 0; i < 80 && fd < 0; i++) {
        if (i % 20 == 0) sendto(s, "quit", 4, 0, (sockaddr *)&a, sizeof a);
        wait_ms(100);
        fd = open_socket(SOCK_DGRAM, kControlPort, true);
    }
    sock_close(s);
    return fd;
}
void announce() { // with autoload the network may not be up yet: wait up to a minute
    std::string ip;
    for (int i = 0; i < 60 && ip.empty(); i++) { ip = lan_ip(); if (ip.empty()) wait_ms(1000); }
    std::string where = "http://" + (ip.empty() ? std::string("<PS5-IP>") : ip) + ":" + std::to_string(kHttpPort);
    if (access_needed()) where += std::string("  \xc2\xb7  ") + L("Code: ", "Code: ") + access_code();
    if (!send_card(std::string(L("Am Handy: ", "On your phone: ")) + where)) console_notify(std::string(L("YT Music läuft: ", "YT Music is running: ")) + where);
}
} // namespace

#ifdef VI_YTM_HOST
void console_notify(const std::string &) {}
#else
struct NotifyRequest { char head[45]; char message[3075]; };
extern "C" int sceKernelSendNotificationRequest(int, NotifyRequest *, size_t, int);
void console_notify(const std::string &text) { // not logged: it names songs and the address
    NotifyRequest r{};
    snprintf(r.message, 1024, "%s", text.c_str());
    sceKernelSendNotificationRequest(0, &r, sizeof r, 0);
}
#endif

int main() {
    net_init();
    make_dir(kData);
    if (FILE *f = fopen((kData + "/language.txt").c_str(), "r")) {
        char code[8] = "";
        if (fgets(code, sizeof code, f)) { code[strcspn(code, "\r\n")] = 0; ui_choose(code); }
        fclose(f);
    }
    const int ctl = take_over();
    if (ctl < 0) { console_notify(L("YT Music: Eine andere Kopie läuft noch und reagiert nicht. Bitte PS5 neu starten.", "YT Music: another copy is running and does not answer. Please restart the PS5.")); return 1; }
    // Logs up to 1.5 named searches, songs and the address: start over once
    if (FILE *f = fopen((kData + "/log-clean").c_str(), "r")) fclose(f);
    else {
        remove((kData + "/ytmusic.log").c_str());
        if (FILE *n = fopen((kData + "/log-clean").c_str(), "w")) fclose(n);
    }
    yt::log::open((kData + "/ytmusic.log").c_str());
#ifndef VI_YTM_HOST
    yt::log::line("YT Music %s, firmware %08x", kVersion, kernel_get_fw_version());
#endif
    int server = -1;
    for (int i = 0; i < 50 && server < 0; i++) { server = open_socket(SOCK_STREAM, kHttpPort, false); if (server < 0) wait_ms(100); }
    if (server < 0 || listen(server, 16)) { console_notify(L("YT Music: Port 9301 ist belegt.", "YT Music: port 9301 is busy.")); return 2; }
    curl_global_init(CURL_GLOBAL_DEFAULT);
    account_init(kData + "/auth.json");
    access_init(kData + "/access.txt");
    std::thread(control, ctl).detach();

    std::string info;
    const bool ok = audio_start(info);
    { std::lock_guard<std::mutex> l(info_mutex); audio_ok = ok; audio_info = info; }
    yt::log::line("audio: %s (%s)", ok ? "ready" : "FAILED", info.c_str());
    if (!ok) console_notify(std::string(L("YT Music: keine Tonausgabe möglich: ", "YT Music: no audio output: ")) + info);

    player::start(kData);
    covers_start(kData + "/covers");
    std::thread([] { for (const char *id : {"home", "library", "library:playlists", "FEmusic_explore", "FEmusic_moods_and_genres"}) catalog_page(id, ""); }).detach(); // ready before anyone looks
    std::thread(announce).detach();
    std::thread(home_app_install, kHttpPort).detach();
    for (;;) {
        const int fd = (int)accept(server, nullptr, nullptr);
        if (fd < 0) { wait_ms(50); continue; }
        if (clients >= 32) { sock_close(fd); continue; }
        clients++;
        std::thread([fd] { serve(fd); sock_close(fd); clients--; }).detach();
    }
}
