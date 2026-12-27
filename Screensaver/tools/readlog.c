// SPDX-License-Identifier: GPL-3.0-or-later
// Prints the log of the screensaver, and whether it is still running (it holds port 9316).
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <sys/socket.h>
#include <unistd.h>
int main(void) {
    struct sockaddr_in a = {0};
    a.sin_family = AF_INET;
    a.sin_port = htons(9316);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    printf("still running: %s\n", bind(fd, (struct sockaddr *)&a, sizeof a) ? "yes" : "no");
    close(fd);
    FILE *f = fopen("/data/screensaver/log.txt", "r");
    char line[600];
    if (!f) puts("no log file");
    else { while (fgets(line, sizeof line, f)) fputs(line, stdout); fclose(f); }
    puts("END");
    fflush(stdout);
    return 0;
}
