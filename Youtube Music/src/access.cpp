// SPDX-License-Identifier: GPL-3.0-or-later
#include "access.h"
#include "core/save_file.hpp"
#include "secret.h"
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <map>
#include <mutex>

namespace {
using Clock = std::chrono::steady_clock;
std::mutex m;
std::string path, key, code; // key: 32 hex digits, the same for all paired devices
bool needed = true;
struct Tries {
    int wrong = 0;
    Clock::time_point locked_until{};
    int wait() const { const auto now = Clock::now(); return now < locked_until ? int(std::chrono::duration_cast<std::chrono::seconds>(locked_until - now).count()) + 1 : 0; }
    int fail(int free) { // after that many wrong ones 30 seconds, doubled each time up to an hour
        if (++wrong % free) return 0;
        const int s = std::min(3600, 30 << std::min(7, wrong / free - 1));
        locked_until = Clock::now() + std::chrono::seconds(s);
        return s;
    }
};
std::map<unsigned, Tries> tries; // by device
Tries all_tries; // someone could have many addresses: a million codes cannot be tried like this either
constexpr int kFree = 5, kFreeAll = 50;

std::string new_key() {
    unsigned char b[16];
    if (!random_bytes(b, sizeof b)) return {};
    std::string s;
    for (unsigned char c : b) { s += "0123456789abcdef"[c >> 4]; s += "0123456789abcdef"[c & 15]; }
    return s;
}
std::string new_code() {
    uint32_t n;
    if (!random_bytes(&n, sizeof n)) return {}; // no code: then no device can be added, instead of a predictable one
    char t[8];
    snprintf(t, sizeof t, "%06u", unsigned(n % 1000000));
    return t;
}
bool same(const std::string &a, const std::string &b) { // takes the same time wherever they differ
    if (a.empty() || a.size() != b.size()) return false;
    unsigned char d = 0;
    for (size_t i = 0; i < a.size(); i++) d |= (unsigned char)(a[i] ^ b[i]);
    return !d;
}
bool save() { return hui::save::write_atomic(path, key + (needed ? "\ncode\n" : "\nopen\n")).empty(); }
} // namespace

void access_init(const std::string &file) {
    std::lock_guard<std::mutex> l(m);
    path = file;
    std::string s;
    hui::save::read_file(path, &s, 256);
    if (s.size() >= 37 && s[32] == '\n' && s.find_first_not_of("0123456789abcdef") == 32) { key = s.substr(0, 32); needed = s.compare(33, 4, "open") != 0; }
    else { key = new_key(); save(); }
    code = new_code();
}
bool access_allowed(const std::string &cookies) {
    std::lock_guard<std::mutex> l(m);
    if (!needed) return true;
    for (size_t p = 0; p < cookies.size();) {
        while (p < cookies.size() && (cookies[p] == ' ' || cookies[p] == ';')) p++;
        const size_t e = std::min(cookies.find(';', p), cookies.size());
        if (cookies.compare(p, 8, "ytmusic=") == 0 && same(cookies.substr(p + 8, e - p - 8), key)) return true;
        p = e;
    }
    return false;
}
bool access_needed() { std::lock_guard<std::mutex> l(m); return needed; }
bool access_need(bool on) { // if it cannot be saved, the code stays on
    std::lock_guard<std::mutex> l(m);
    needed = on;
    if (save()) return true;
    needed = true;
    return false;
}
bool access_forget_devices() {
    std::lock_guard<std::mutex> l(m);
    key = new_key(); code = new_code();
    return save() && !key.empty();
}
std::string access_code() { std::lock_guard<std::mutex> l(m); return code; }
int access_pair(const std::string &given, unsigned from, std::string &cookie) {
    std::lock_guard<std::mutex> l(m);
    if (tries.size() > 256) tries.clear();
    Tries &mine = tries[from];
    if (const int wait = std::max(mine.wait(), all_tries.wait())) return wait;
    if (!key.empty() && same(given, code)) { tries.erase(from); all_tries = {}; cookie = key; return 0; }
    const int wait = std::max(mine.fail(kFree), all_tries.fail(kFreeAll));
    return wait ? wait : -1;
}
