// SPDX-License-Identifier: GPL-3.0-or-later
// After miami-ytradio. The names are looked up all at once, because one without an answer can take ten seconds.
#include "netcheck.h"
#include <algorithm>
#include <cstdint>
#include <future>
#ifdef VI_YTM_HOST
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#else
#include "console_curl.h"
#endif

namespace {
enum Result { good, bad, none }; // a public address, a useless one, no answer

bool useless(uint32_t network_order) {
    const unsigned char *b = reinterpret_cast<const unsigned char *>(&network_order);
    return b[0] == 0 || b[0] == 127 || b[0] == 10 || (b[0] == 172 && b[1] >= 16 && b[1] <= 31) || (b[0] == 192 && b[1] == 168) || (b[0] == 169 && b[1] == 254);
}
Result lookup(const char *host) {
#ifndef VI_YTM_HOST
    uint32_t a = 0;
    if (console_curl_resolve(host, &a)) return none;
    return useless(a) ? bad : good;
#else
    addrinfo want{}, *list = nullptr;
    want.ai_family = AF_INET;
    want.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host, "443", &want, &list) || !list) return none;
    Result r = bad;
    for (addrinfo *p = list; p; p = p->ai_next) if (!useless(reinterpret_cast<sockaddr_in *>(p->ai_addr)->sin_addr.s_addr)) r = good;
    freeaddrinfo(list);
    return r;
#endif
}
} // namespace

NetCheck net_check() {
    static const struct { const char *host, *domain; } needed[] = {
        {"www.youtube.com", "youtube.com"}, {"music.youtube.com", "youtube.com"}, {"youtubei.googleapis.com", "googleapis.com"},
        {"oauth2.googleapis.com", "googleapis.com"}, {"redirector.googlevideo.com", "googlevideo.com"}, {"i.ytimg.com", "ytimg.com"}, {"yt3.ggpht.com", "ggpht.com"}};
    std::vector<std::future<Result>> asked, others;
    for (auto &n : needed) asked.push_back(std::async(std::launch::async, lookup, n.host));
    for (const char *host : {"www.cloudflare.com", "www.wikipedia.org"}) others.push_back(std::async(std::launch::async, lookup, host));

    NetCheck out;
    size_t silent = 0;
    for (size_t i = 0; i < asked.size(); i++) {
        const Result r = asked[i].get();
        if (r == none) silent++;
        if (r != good && std::find(out.blocked.begin(), out.blocked.end(), needed[i].domain) == out.blocked.end()) out.blocked.push_back(needed[i].domain);
    }
    bool online = false;
    for (auto &o : others) if (o.get() == good) online = true;
    if (out.blocked.empty()) return out;
    out.kind = !online && silent == asked.size() ? NetCheck::offline : NetCheck::dns_blocked; // a block answers, an outage does not
    if (out.kind == NetCheck::offline) out.blocked.clear();
    return out;
}
