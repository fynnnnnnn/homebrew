// SPDX-License-Identifier: GPL-3.0-or-later
#include "covers.h"
#include "net_compat.h"
#include "yt/http.hpp"
#include "yt/log.hpp"
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <dirent.h>
#include <list>
#include <mutex>
#include <set>
#include <sys/stat.h>
#include <thread>
#include <unordered_map>

namespace {
using Data = std::shared_ptr<const std::string>;
constexpr size_t kMemory = 12u * 1024 * 1024;
constexpr unsigned long long kDisk = 120ull * 1024 * 1024;
std::string dir;
std::mutex m;
std::condition_variable changed;
std::list<std::pair<std::string, Data>> recent; // most recently used first
std::unordered_map<std::string, decltype(recent)::iterator> index_;
size_t held = 0;
std::set<std::string> busy; // being fetched right now: a second request waits instead of downloading it again
std::deque<std::pair<std::string, int>> ahead;

bool allowed(const std::string &url) { // Google's picture servers only: this is not an open proxy
    if (url.rfind("https://", 0) != 0 || url.size() > 700) return false;
    for (unsigned char c : url) if (c <= 32 || c >= 127) return false;
    const size_t slash = url.find('/', 8);
    if (slash == std::string::npos) return false;
    const std::string host = url.substr(8, slash - 8);
    for (char c : host) if (!isalnum((unsigned char)c) && c != '.' && c != '-') return false;
    for (const std::string zone : {".ytimg.com", ".googleusercontent.com", ".ggpht.com"})
        if (host.size() > zone.size() && host.compare(host.size() - zone.size(), zone.size(), zone) == 0) return true;
    return false;
}
std::string sized(const std::string &url, int size) { // ".../abc=w60-h60-l90-rj" -> the size that is really shown
    const size_t eq = url.rfind('=');
    if (eq == std::string::npos || eq < url.rfind('/') || eq + 2 >= url.size() || (url[eq + 1] != 'w' && url[eq + 1] != 's') || !isdigit((unsigned char)url[eq + 2])) return url;
    const std::string n = std::to_string(size);
    return url.substr(0, eq) + "=w" + n + "-h" + n + "-p-l80-rj";
}
std::string file_of(const std::string &url) {
    uint64_t h = 1469598103934665603ull, g = 0x9e3779b97f4a7c15ull;
    for (unsigned char c : url) { h = (h ^ c) * 1099511628211ull; g = (g ^ (h >> 7)) * 0xff51afd7ed558ccdull; }
    char name[40];
    snprintf(name, sizeof name, "/%016llx%08llx", (unsigned long long)h, (unsigned long long)(g >> 32));
    return dir + name;
}
Data read_file(const std::string &path) {
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) return nullptr;
    auto s = std::make_shared<std::string>();
    char b[16384];
    for (size_t n; (n = fread(b, 1, sizeof b, f)) > 0 && s->size() < 2u << 20;) s->append(b, n);
    fclose(f);
    return s->size() > 100 ? s : nullptr;
}
void write_file(const std::string &path, const std::string &body) {
    static std::atomic<unsigned> serial{0};
    const std::string tmp = path + "." + std::to_string(serial++) + ".tmp";
    FILE *f = fopen(tmp.c_str(), "wb");
    if (!f) return;
    bool ok = fwrite(body.data(), 1, body.size(), f) == body.size();
    if (fclose(f)) ok = false;
    if (!ok || !replace_file(tmp, path)) remove(tmp.c_str());
}
void keep(const std::string &url, const Data &d) { // under m
    if (index_.count(url)) return;
    recent.emplace_front(url, d);
    index_[url] = recent.begin();
    held += d->size();
    while (held > kMemory) { held -= recent.back().second->size(); index_.erase(recent.back().first); recent.pop_back(); }
}
void tidy_disk() { // oldest files go once the folder is too big
    struct File { std::string path; long long when; unsigned long long size; };
    std::vector<File> files;
    unsigned long long sum = 0;
    DIR *d = opendir(dir.c_str());
    if (!d) return;
    while (dirent *e = readdir(d)) {
        const std::string p = dir + "/" + e->d_name;
        struct stat st;
        if (e->d_name[0] == '.' || stat(p.c_str(), &st) || (st.st_mode & S_IFMT) != S_IFREG) continue;
        if (p.size() > 4 && p.compare(p.size() - 4, 4, ".tmp") == 0) { remove(p.c_str()); continue; }
        files.push_back({p, (long long)st.st_mtime, (unsigned long long)st.st_size});
        sum += files.back().size;
    }
    closedir(d);
    yt::log::line("covers: %zu on disk, %llu KB", files.size(), sum / 1024);
    if (sum <= kDisk) return;
    std::sort(files.begin(), files.end(), [](const File &a, const File &b) { return a.when < b.when; });
    for (auto &f : files) { if (sum <= kDisk * 3 / 4) break; if (!remove(f.path.c_str())) sum -= f.size; }
}
} // namespace

Data cover_get(const std::string &address, int size) {
    if (!allowed(address)) return nullptr;
    const std::string url = sized(address, std::clamp(size, 40, 720));
    {
        std::unique_lock<std::mutex> l(m);
        for (;;) {
            const auto it = index_.find(url);
            if (it != index_.end()) { recent.splice(recent.begin(), recent, it->second); return it->second->second; }
            if (!busy.count(url)) break;
            changed.wait(l);
        }
        busy.insert(url);
    }
    const std::string path = file_of(url);
    Data d = read_file(path);
    if (!d) {
        yt::http::Request q;
        q.url = url;
        q.timeout_s = 8;
        q.max_bytes = 1024 * 1024;
        const auto r = yt::http::perform(q);
        if (r.http_ok() && r.body.size() > 100) { d = std::make_shared<const std::string>(r.body); write_file(path, *d); }
    }
    std::lock_guard<std::mutex> l(m);
    busy.erase(url);
    if (d) keep(url, d);
    changed.notify_all();
    return d;
}
void covers_prefetch(const std::vector<std::string> &urls, int size) {
    std::lock_guard<std::mutex> l(m);
    for (auto &u : urls) if (ahead.size() < 200 && !u.empty()) ahead.emplace_back(u, size);
    changed.notify_all();
}
void covers_start(const std::string &folder) {
    dir = folder;
    make_dir(dir);
    std::thread(tidy_disk).detach();
    for (int i = 0; i < 2; i++) std::thread([] {
        for (;;) {
            std::pair<std::string, int> next;
            {
                std::unique_lock<std::mutex> l(m);
                changed.wait(l, [] { return !ahead.empty(); });
                next = ahead.front();
                ahead.pop_front();
            }
            cover_get(next.first, next.second);
        }
    }).detach();
}
