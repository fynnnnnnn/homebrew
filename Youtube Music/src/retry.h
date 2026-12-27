// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <chrono>
#include <thread>

// The next page of a list: a connection that is gone for a moment must not cut the list short
template <class F> bool with_retries(F fetch) {
    for (const int wait_s : {1, 3}) {
        if (fetch()) return true;
        std::this_thread::sleep_for(std::chrono::seconds(wait_s));
    }
    return fetch();
}
