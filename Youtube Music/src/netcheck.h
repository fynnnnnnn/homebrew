// SPDX-License-Identifier: GPL-3.0-or-later
// Is YouTube reachable by name? Blocklists for a jailbroken console (nanoDNS, Pi-hole, AdGuard, router lists) sometimes
// catch YouTube's domains as well, and then every song fails. A name that does not resolve, or only to an address where
// YouTube never is (0.0.0.0, 127.x, the home network), counts as blocked.
#pragma once
#include <string>
#include <vector>

struct NetCheck {
    enum Kind { ok, dns_blocked, offline } kind = ok; // offline: other names do not resolve either
    std::vector<std::string> blocked;                 // the domains to allow, as they are written in a blocklist
};
NetCheck net_check();
