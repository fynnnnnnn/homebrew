// SPDX-License-Identifier: GPL-3.0-or-later
// Only asks: what has the helper inside SceShellUI counted so far? Twice, two seconds apart.
#include "helper.h"
#include <arpa/inet.h>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
extern "C" __attribute__((weak)) int sceSystemServiceGetAppIdOfRunningBigApp(void);
int main() {
    const int fd = socket(AF_INET, SOCK_DGRAM, 0);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(helper::port);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    connect(fd, (sockaddr *)&a, sizeof a);
    for (int i = 0; i < 2; i++) {
        helper::Message m{};
        m.magic = helper::magic; m.command = helper::Report; m.number = 900000 + i; // no build: only an answer, nothing else
        send(fd, &m, sizeof m, 0);
        usleep(300000);
        helper::Answer r{};
        const bool ok = recv(fd, &r, sizeof r, MSG_DONTWAIT) == (ssize_t)sizeof r;
        printf("answer %d: helper %08x, controllers %u, reads %u, inputs %u, state %u, shown %u times, app %08x\n", ok, r.build, r.pads, r.reads, r.inputs, r.state, r.shows,
               sceSystemServiceGetAppIdOfRunningBigApp ? (unsigned)sceSystemServiceGetAppIdOfRunningBigApp() : 0);
        if (!i) sleep(2);
    }
    for (const char *path : {"/state", "/theme/embers.jpg"}) { // does the menu answer?
        const int web = socket(AF_INET, SOCK_STREAM, 0);
        a.sin_port = htons(9320);
        char text[1024];
        ssize_t n = 0, all = 0;
        if (!connect(web, (sockaddr *)&a, sizeof a)) {
            const int size = snprintf(text, sizeof text, "GET %s HTTP/1.1\r\nHost: 127.0.0.1:9320\r\n\r\n", path);
            send(web, text, (size_t)size, 0);
            n = recv(web, text, sizeof text - 1, MSG_WAITALL);
            all = n;
            char rest[4096];
            for (ssize_t k; (k = recv(web, rest, sizeof rest, 0)) > 0;) all += k;
        }
        text[n > 0 ? n : 0] = 0;
        const char *body = strstr(text, "\r\n\r\n");
        printf("menu %s: %.15s, %d bytes %s\n", path, text, (int)all, body && path[1] == 's' ? body + 4 : "");
        close(web);
    }
    return 0;
}
