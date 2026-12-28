// SPDX-License-Identifier: GPL-3.0-or-later
#include "web.h"
#include "json.h"
#include "net_compat.h"
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <map>
#include <mutex>
#include <thread>

namespace {
using Clock = std::chrono::steady_clock;
constexpr int kClients = 32, kPerDevice = 12, kConsole = 16; // at once; browsers open six. The console has places of its own
constexpr auto kReadTime = std::chrono::seconds(5), kSendTime = std::chrono::seconds(30); // for the whole request and the whole answer
constexpr size_t kHeadMax = 16384, kBodyMax = 8192;

std::string lower(std::string s) { for (char &c : s) c = char(tolower((unsigned char)c)); return s; }
std::string url_decode(const std::string &s) {
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '+') o += ' ';
        else if (s[i] == '%' && i + 2 < s.size() && isxdigit((unsigned char)s[i + 1]) && isxdigit((unsigned char)s[i + 2])) { o += char(strtol(s.substr(i + 1, 2).c_str(), nullptr, 16)); i += 2; }
        else o += s[i];
    }
    return o;
}
bool send_all(int fd, const char *p, size_t n, Clock::time_point until) {
    while (n) {
        if (Clock::now() >= until) return false;
        const auto k = send(fd, p, n, MSG_NOSIGNAL);
        if (k <= 0) return false;
        p += k; n -= size_t(k);
    }
    return true;
}
void send_reply(int fd, const web::Reply &r) {
    std::string head = "HTTP/1.1 " + std::to_string(r.code) + (r.code == 200 ? " OK" : " Error") + "\r\nContent-Type: " + r.type + "\r\nContent-Length: " + std::to_string(r.body.size()) +
        "\r\nConnection: close\r\nCache-Control: " + r.cache + "\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\n";
    if (!r.cookie.empty()) head += "Set-Cookie: " + r.cookie + "; Path=/; Max-Age=34560000; HttpOnly; SameSite=Strict\r\n";
    head += "\r\n";
    sock_timeout(fd, 5);
    const auto until = Clock::now() + kSendTime;
    if (send_all(fd, head.data(), head.size(), until)) send_all(fd, r.body.data(), r.body.size(), until);
}
// The console's own browser: it comes from 127.x, or from the console's own network address
bool from_console(int fd, unsigned from) {
#ifdef VI_YTM_HOST
    (void)fd;
    return ntohl(from) == INADDR_LOOPBACK; // PC test: 127.0.0.2 and so on play other devices
#else
    sockaddr_in me{};
    socklen_compat n = sizeof me;
    return ntohl(from) >> 24 == 127 || (!getsockname(fd, (sockaddr *)&me, &n) && from == me.sin_addr.s_addr);
#endif
}
// Who is connected right now, so that a single device cannot take all places
std::mutex clients_mutex;
std::map<unsigned, int> clients; // address -> connections; 0 = the console itself
int others = 0;
bool enter(unsigned who) {
    std::lock_guard<std::mutex> l(clients_mutex);
    const auto it = clients.find(who);
    const int now = it == clients.end() ? 0 : it->second;
    if (who ? others >= kClients || now >= kPerDevice : now >= kConsole) return false;
    clients[who]++;
    if (who) others++;
    return true;
}
void leave(unsigned who) {
    std::lock_guard<std::mutex> l(clients_mutex);
    if (!--clients[who]) clients.erase(who);
    if (who) others--;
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

bool read_more(int fd, std::string &to, Clock::time_point until) {
    const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(until - Clock::now()).count();
    if (left <= 0) return false;
    sock_timeout(fd, int(left / 1000) + 1);
    char b[2048];
    const auto n = recv(fd, b, sizeof b, 0);
    if (n <= 0) return false;
    to.append(b, size_t(n));
    return true;
}
void handle(int fd, unsigned from, bool console, const std::function<web::Reply(const web::Request &)> &answer) {
    const auto until = Clock::now() + kReadTime;
    std::string raw;
    size_t end;
    while ((end = raw.find("\r\n\r\n")) == std::string::npos) if (raw.size() > kHeadMax || !read_more(fd, raw, until)) return;

    const size_t line = raw.find("\r\n"), a = raw.find(' '), z = a == std::string::npos ? a : raw.find(' ', a + 1);
    if (z == std::string::npos || z > line) return;
    const std::string method = raw.substr(0, a), target = raw.substr(a + 1, z - a - 1);
    const size_t mark = target.find('?');
    web::Request q;
    q.path = target.substr(0, mark);
    if (mark != std::string::npos) q.query = target.substr(mark + 1);

    size_t length = 0;
    std::string host;
    bool own_page = false; // our page sends a header of its own; a form on another web site cannot
    for (size_t p = line + 2, e; p < end; p = e + 2) {
        e = raw.find("\r\n", p);
        const size_t colon = std::min(raw.find(':', p), e);
        const std::string name = lower(raw.substr(p, colon - p));
        std::string value = colon < e ? raw.substr(colon + 1, e - colon - 1) : std::string();
        value.erase(0, value.find_first_not_of(" \t"));
        if (name == "content-length") length = size_t(strtoul(value.c_str(), nullptr, 10));
        else if (name == "x-ytmusic") own_page = true;
        else if (name == "cookie") q.cookies += value + ";";
        else if (name == "host") host = lower(value);
    }
    const bool known_host = own_host(host);
    q.from = from;
    q.console = known_host && console;
#ifdef VI_YTM_HOST
    q.console = q.console && host.rfind("127.0.0.1", 0) == 0; // PC test: any other name plays a phone too
#endif
    if (method == "GET") return send_reply(fd, known_host ? answer(q) : web::Reply{403, "unknown host name, use the console's IP address"});
    if (method != "POST") return send_reply(fd, {405, "method not allowed"});
    if (length > kBodyMax) return send_reply(fd, {413, "too large"});
    q.post = true;
    q.body = raw.substr(end + 4);
    while (q.body.size() < length) if (!read_more(fd, q.body, until)) return;
    q.body.resize(length);
    send_reply(fd, own_page && known_host ? answer(q) : web::Reply{403, "header required"}); // only after reading everything, or the answer gets lost
}
} // namespace

namespace web {
std::string Request::arg(const std::string &name, size_t most) const {
    for (size_t p = 0; p < query.size();) {
        const size_t end = std::min(query.find('&', p), query.size()), eq = query.find('=', p);
        if (eq < end && query.compare(p, eq - p, name) == 0) return utf8(url_decode(query.substr(eq + 1, end - eq - 1)), most);
        p = end + 1;
    }
    return {};
}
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
std::string lan_ip() { // a "connected" UDP socket reveals the address, nothing is sent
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
void serve(int listening, const std::function<Reply(const Request &)> &answer) {
    for (;;) {
        sockaddr_in a{};
        socklen_compat n = sizeof a;
        const int fd = (int)accept(listening, (sockaddr *)&a, &n);
        if (fd < 0) { std::this_thread::sleep_for(std::chrono::milliseconds(50)); continue; }
        const unsigned from = a.sin_addr.s_addr;
        const bool console = from_console(fd, from);
        const unsigned who = console ? 0 : from;
        if (!enter(who)) { sock_close(fd); continue; }
        std::thread([=, &answer] { handle(fd, from, console, answer); sock_close(fd); leave(who); }).detach();
    }
}
} // namespace web
