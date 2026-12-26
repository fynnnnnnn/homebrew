// SPDX-License-Identifier: GPL-3.0-or-later
#include "curl_pool.h"
#include <mutex>
#include <vector>
static std::mutex m;
static std::vector<CURL *> idle;
CURL *curl_take() {
    {
        std::lock_guard<std::mutex> l(m);
        if (!idle.empty()) { CURL *c = idle.back(); idle.pop_back(); return c; }
    }
    return curl_easy_init();
}
void curl_give(CURL *c) {
    if (!c) return;
    curl_easy_reset(c); // clears the options, keeps connections, sessions and the certificate cache
    std::lock_guard<std::mutex> l(m);
    if (idle.size() < 8) idle.push_back(c);
    else curl_easy_cleanup(c);
}
