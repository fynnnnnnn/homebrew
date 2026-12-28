// SPDX-License-Identifier: GPL-3.0-or-later
// The web server: takes requests apart, turns foreign web sites away and sends the answers.
#pragma once
#include <functional>
#include <string>

namespace web {
struct Request {
    bool post = false;
    std::string path, query; // "/api/list" and "id=...&from=0"
    std::string cookies, body;
    bool console = false; // from the console's own browser
    unsigned from = 0;    // the device's IPv4 address
    std::string arg(const std::string &name, size_t most) const; // a value from the query, decoded
};
struct Reply {
    int code = 200;
    std::string body;
    const char *type = "text/plain", *cache = "no-store";
    std::string cookie{}; // to set, for a very long time
};
// -1 = the port is busy. loopback: only this console can reach it
int open_socket(int type, int port, bool loopback);
std::string lan_ip(); // the console's address on the home network, empty without one
// Answers every request in a thread of its own; never returns
void serve(int listening, const std::function<Reply(const Request &)> &answer);
} // namespace web
