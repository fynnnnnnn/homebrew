#pragma once
// vi-ytm 2.1: is YouTube reachable by name? Blocklists for a jailbroken console (nanoDNS, Pi-hole, AdGuard, router
// lists) sometimes also catch YouTube's domains, and then every song fails with "resolve". This looks each domain the
// radio needs up with the console's resolver: a name that does not resolve, or resolves to 0.0.0.0, 127.x or a local
// address (a sinkhole: YouTube is never there), is blocked. When the control domains fail too there is no DNS / Internet
// at all.
#include <string>
#include <vector>

struct NetCheck{
 enum Kind{ok,dns_blocked,offline} kind=ok;
 std::vector<std::string> blocked;   // the domains to allow, as a user writes them in a blocklist ("googlevideo.com")
};
NetCheck net_check();
// for tests: the same with other names ({looked-up host, domain shown}); control = hosts that must resolve online
NetCheck net_check_hosts(const std::vector<std::pair<std::string,std::string>> &hosts,const std::vector<std::string> &control);
bool net_sinkhole(unsigned ipv4_host_order);   // 0.0.0.0, 127.x, 10.x, 172.16-31.x, 192.168.x, 169.254.x
