// SPDX-License-Identifier: GPL-3.0-or-later
// Sockets for the console and (only for testing) for Windows.
#pragma once
#include <string>
#include <sys/stat.h>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <direct.h>
#include <windows.h>
typedef int socklen_compat;
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif
inline void sock_close(int fd) { closesocket((SOCKET)fd); }
inline void sock_timeout(int fd, int seconds) {
    DWORD ms = DWORD(seconds) * 1000;
    setsockopt((SOCKET)fd, SOL_SOCKET, SO_RCVTIMEO, (const char *)&ms, sizeof ms);
    setsockopt((SOCKET)fd, SOL_SOCKET, SO_SNDTIMEO, (const char *)&ms, sizeof ms);
}
inline void make_dir(const std::string &p) { _mkdir(p.c_str()); }
inline bool replace_file(const std::string &from, const std::string &to) { return MoveFileExA(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING) != 0; }
inline void net_init() { WSADATA d; WSAStartup(MAKEWORD(2, 2), &d); }
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#include <cstdio>
typedef socklen_t socklen_compat;
inline void sock_close(int fd) { close(fd); }
inline void sock_timeout(int fd, int seconds) {
    timeval t{};
    t.tv_sec = seconds;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof t);
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &t, sizeof t);
}
inline void make_dir(const std::string &p) { mkdir(p.c_str(), 0777); }
inline bool replace_file(const std::string &from, const std::string &to) { return !rename(from.c_str(), to.c_str()); }
inline void net_init() {}
#endif
