// SPDX-License-Identifier: GPL-3.0-or-later
// Presses "home screen icon: add" in the menu of the running screensaver and waits for the result.
#include <arpa/inet.h>
#include <cstdio>
#include <cstring>
#include <netinet/in.h>
#include <string>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
static std::string ask(const char *line) {
    const int fd = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(9320);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    std::string all;
    if (!connect(fd, (sockaddr *)&a, sizeof a)) {
        const std::string q = std::string(line) + " HTTP/1.1\r\nHost: 127.0.0.1:9320\r\nX-Screensaver: 1\r\n\r\n";
        send(fd, q.data(), q.size(), 0);
        char b[2048];
        for (ssize_t n; (n = recv(fd, b, sizeof b, 0)) > 0;) all.append(b, (size_t)n);
    }
    close(fd);
    const size_t body = all.find("\r\n\r\n");
    return body == std::string::npos ? "no answer" : all.substr(body + 4);
}
int main() {
    printf("%s\n", ask("POST /tile/add").c_str());
    std::string s;
    for (int i = 0; i < 40; i++) { sleep(1); s = ask("GET /state"); if (s.find("\"tile\":2") == s.npos) { printf("after %d s\n", i + 1); break; } }
    printf("%s\n", s.c_str());
    for (const char *p : {"/user/app/SCRV00001/sce_sys/param.json", "/user/app/SCRV00001/sce_sys/icon0.png", "/user/appmeta/SCRV00001/param.json", "/user/appmeta/SCRV00001/icon0.png", "/data/screensaver/tile"}) { struct stat t{}; printf("%s: %d bytes\n", p, stat(p, &t) ? -1 : (int)t.st_size); }
    return 0;
}
