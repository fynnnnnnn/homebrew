// SPDX-License-Identifier: GPL-3.0-or-later
#include "app_dns.h"
#include <arpa/inet.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <time.h>
#ifdef _WIN32
#define close_fd(s) closesocket((SOCKET)(s))
#else
#include <sys/types.h>
#include <net/route.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <unistd.h>
#define close_fd(s) close(s)
#endif

int app_dns_wants(const char *name) {
    static const char *const zones[] = {"youtube.com", "youtu.be", "googleapis.com", "googlevideo.com", "ytimg.com", "ggpht.com", "googleusercontent.com", "accounts.google.com"};
    const size_t n = strlen(name);
    for (size_t i = 0; i < sizeof zones / sizeof zones[0]; i++) {
        const size_t z = strlen(zones[i]);
        if (n >= z && !strcasecmp(name + n - z, zones[i]) && (n == z || name[n - z - 1] == '.')) return 1;
    }
    return 0;
}

// Position behind a name in the answer, -1 when it runs past the packet
static int skip_name(const unsigned char *p, int n, int at) {
    while (at < n) {
        const int c = p[at];
        if (!c) return at + 1;
        if ((c & 0xc0) == 0xc0) return at + 2 <= n ? at + 2 : -1;
        if (c & 0xc0) return -1;
        at += c + 1;
    }
    return -1;
}

int app_dns_query(uint32_t server, int port, const char *name, uint32_t *address) {
    unsigned char q[300], r[1500];
    static unsigned counter;
    const unsigned id = ((unsigned)time(NULL) * 2654435761u >> 12 ^ (unsigned)clock() ^ ++counter * 40503u) & 0xffff;
    memset(q, 0, 12);
    q[0] = (unsigned char)(id >> 8);
    q[1] = (unsigned char)id;
    q[2] = 1; // recursion wanted
    q[5] = 1; // one question
    int len = 12;
    for (const char *s = name; *s;) {
        const char *dot = strchr(s, '.');
        const size_t k = dot ? (size_t)(dot - s) : strlen(s);
        if (!k || k > 63 || len + (int)k + 6 > (int)sizeof q) return -1;
        q[len++] = (unsigned char)k;
        memcpy(q + len, s, k);
        len += (int)k;
        s += k;
        if (*s) s++;
    }
    static const unsigned char tail[5] = {0, 0, 1, 0, 1}; // end of the name, type A, class IN
    memcpy(q + len, tail, 5);
    len += 5;

    struct sockaddr_in to;
    memset(&to, 0, sizeof to);
    to.sin_family = AF_INET;
    to.sin_port = htons((unsigned short)port);
    to.sin_addr.s_addr = server;
    const int fd = (int)socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return -1;
#ifdef _WIN32
    const DWORD wait = 1500;
#else
    const struct timeval wait = {1, 500000};
#endif
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, (const char *)&wait, sizeof wait);
    int result = -1;
    if (!connect(fd, (struct sockaddr *)&to, sizeof to)) { // connected: only answers of this server arrive
        for (int attempt = 0; attempt < 2 && result == -1; attempt++) {
            if (send(fd, (const char *)q, (size_t)len, 0) != len) continue;
            const int n = (int)recv(fd, (char *)r, sizeof r, 0);
            // same id, answer bit, no error, same question
            if (n < len || r[0] != q[0] || r[1] != q[1] || !(r[2] & 0x80)) continue;
            if ((r[3] & 15) || memcmp(r + 12, q + 12, (size_t)len - 12)) { result = -2; break; }
            int at = len;
            const int answers = r[6] << 8 | r[7];
            result = -2;
            for (int i = 0; i < answers; i++) {
                at = skip_name(r, n, at);
                if (at < 0 || at + 10 > n) break;
                const int type = r[at] << 8 | r[at + 1], size = r[at + 8] << 8 | r[at + 9];
                at += 10;
                if (at + size > n) break;
                if (type == 1 && size == 4 && r[at] != 0 && r[at] != 127) { // 0.0.0.0 and 127.x mean blocked
                    memcpy(address, r + at, 4);
                    result = 0;
                    break;
                }
                at += size;
            }
        }
    }
    close_fd(fd);
    return result;
}

#ifndef DNS_PORT // the test sets these
#define DNS_PORT 53
#define DNS_PAUSE 30
#endif

// The gateway of the default route in an answer of sysctl NET_RT_DUMP, 0 when there is none
static uint32_t gateway_in(const unsigned char *p, size_t n) {
    enum { HEAD = 152, DST = 1, GATEWAY = 2, NETMASK = 4, UP = 1, VIA_GATEWAY = 2 }; // struct rt_msghdr of FreeBSD 11, version 5
#ifdef __FreeBSD__
    _Static_assert(sizeof(struct rt_msghdr) == HEAD && offsetof(struct rt_msghdr, rtm_flags) == 8 && offsetof(struct rt_msghdr, rtm_addrs) == 12, "rt_msghdr");
#endif
    while (n >= HEAD) {
        const size_t size = (size_t)(p[0] | p[1] << 8);
        if (size < HEAD || size > n) return 0;
        const int flags = p[8] | p[9] << 8, addrs = p[12];
        if (p[2] == 5 && (flags & UP) && (flags & VIA_GATEWAY) && (addrs & DST) && (addrs & GATEWAY)) {
            uint32_t found[3] = {0, 0, 0}; // destination, gateway, netmask
            size_t at = HEAD;
            int ok = 1;
            for (int i = 0; i < 3 && ok; i++) {
                if (!(addrs & 1 << i)) continue;
                if (at >= size) { ok = 0; break; }
                const size_t len = p[at]; // of the sockaddr; an empty netmask has 0
                if (at + len > size) { ok = 0; break; }
                if (i < 2 && (len < 8 || p[at + 1] != AF_INET)) ok = 0;
                for (size_t k = 4; k < 8 && k < len; k++) ((unsigned char *)&found[i])[k - 4] = p[at + k];
                at += len ? (len + 7) / 8 * 8 : 8;
            }
            if (ok && !found[0] && !found[2] && found[1]) return found[1];
        }
        p += size;
        n -= size;
    }
    return 0;
}
#ifndef DNS_TEST
static uint32_t gateway(void) {
    uint32_t out = 0;
#ifdef __FreeBSD__
    int mib[6] = {CTL_NET, PF_ROUTE, 0, AF_INET, NET_RT_DUMP, 0};
    size_t n = 0;
    if (sysctl(mib, 6, NULL, &n, NULL, 0) || !n) return 0;
    n += 4096; // it can grow in between
    unsigned char *p = malloc(n);
    if (p && !sysctl(mib, 6, p, &n, NULL, 0)) out = gateway_in(p, n);
    free(p);
#endif
    return out;
}
// Whom to ask, best first
static int servers(uint32_t out[2]) {
    char text[64] = "";
    struct in_addr a;
    FILE *f = fopen("/data/ytmusic/dns.txt", "r");
    if (f) {
        if (!fgets(text, sizeof text, f)) text[0] = 0;
        fclose(f);
        text[strcspn(text, " \t\r\n")] = 0;
        if (inet_pton(AF_INET, text, &a) == 1) { out[0] = a.s_addr; return 1; }
    }
    // our own address on the home network (a "connected" UDP socket reveals it, nothing is sent), and its .1
    const int s = (int)socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0) return 0;
    struct sockaddr_in to, me;
    memset(&to, 0, sizeof to);
    memset(&me, 0, sizeof me);
    to.sin_family = AF_INET;
    to.sin_port = htons(53);
    to.sin_addr.s_addr = htonl(0x08080808);
    socklen_t n = sizeof me;
    int count = 0;
    if (!connect(s, (struct sockaddr *)&to, sizeof to) && !getsockname(s, (struct sockaddr *)&me, &n) && me.sin_addr.s_addr) {
        const uint32_t guess = htonl((ntohl(me.sin_addr.s_addr) & 0xffffff00u) | 1), real = gateway();
        if (real) out[count++] = real;
        if (guess != real) out[count++] = guess;
    }
    close_fd(s);
    return count;
}
#endif

// Answers are kept for ten minutes, and only one question is asked at a time: a home router drops a burst of them,
// and every dropped one costs a timeout. For the same reason a server that never answers is not asked for every name:
// then the next one is tried, and after the last one there is a pause, in which the console's own resolver does it.
int app_dns_lookup(const char *name, uint32_t *address) {
    static struct { char name[128]; uint32_t address; time_t until; } known[64];
    static unsigned next;
    static uint32_t server[2];
    static int count, at, misses, answered;
    static time_t pause_until;
    static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
    if (strlen(name) >= sizeof known[0].name) return -1;
    pthread_mutex_lock(&lock);
    const time_t now = time(NULL);
    int result = -1;
    for (unsigned i = 0; i < 64 && result; i++)
        if (known[i].until > now && !strcasecmp(known[i].name, name)) { *address = known[i].address; result = 0; }
    if (result && now >= pause_until) {
        if (!count) { count = servers(server); at = misses = answered = 0; }
        while (at < count) {
            result = app_dns_query(server[at], DNS_PORT, name, address);
            if (result != -1) { answered = 1; misses = 0; break; }
            if (++misses < (answered ? 4 : 1)) break; // one that has answered before may miss a few
            misses = answered = 0;
            if (++at == count) { count = 0; pause_until = time(NULL) + DNS_PAUSE; break; } // then look for the router again
        }
        if (!result) {
            strcpy(known[next].name, name);
            known[next].address = *address;
            known[next].until = now + 600;
            next = (next + 1) % 64;
        }
    }
    pthread_mutex_unlock(&lock);
    return result;
}
