// Stand-in for the sockets and the sleeping of the console: one mailbox in memory, see host/test.cpp
#pragma once
#include <cstddef>
#include <cstdint>
typedef int socklen_t;
struct in_addr_ { std::uint32_t s_addr; };
struct sockaddr { char bytes[16]; };
struct sockaddr_in { std::uint16_t sin_family, sin_port; in_addr_ sin_addr; char zero[8]; };
enum { AF_INET = 2, SOCK_DGRAM = 2, MSG_DONTWAIT = 0 };
#define INADDR_LOOPBACK 0x7f000001u
inline std::uint16_t htons(std::uint16_t v) { return v; }
inline std::uint32_t htonl(std::uint32_t v) { return v; }
int socket(int, int, int);
int bind(int, sockaddr *, int);
long recvfrom(int, void *, std::size_t, int, sockaddr *, socklen_t *);
long sendto(int, const void *, std::size_t, int, sockaddr *, int);
