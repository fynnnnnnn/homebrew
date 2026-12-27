// SPDX-License-Identifier: GPL-3.0-or-later
// Screensaver for the PS5: covers a running game with a moving picture or a clock when nobody touches a controller for a while.
// This payload stays in the background, decides (saver.h) and tells the helper inside SceShellUI (helper.cpp) what to do.
// The loader is the one of YT Music (../Youtube Music/vendor/shellui-loader).
#include "assets.h"
#include "helper.h"
#include "menu.h"
#include "own.h"
#include "saver.h"
#include "stable_shellui_injector.hpp"
#include "tile.h"
#include <algorithm>
#include <arpa/inet.h>
#include <atomic>
#include <csignal>
#include <dirent.h>
#include <pthread.h>
#include <cstdarg>
#include <cstdio>
#include <initializer_list>
#include <netinet/in.h>
#include <ps5/kernel.h>
#include <ps5/mdbg.h>
#include <ps5/nid.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <sys/user.h>
#include <thread>
#include <time.h>
#include <unistd.h>

struct NotifyRequest { char head[45]; char message[3075]; };
struct AppInfo { uint32_t app_id; uint64_t unknown1; char title_id[14]; char unknown2[0x3c]; };
extern "C" {
int sceKernelSendNotificationRequest(int, NotifyRequest *, size_t, int);
int sceAppInstUtilInitialize(void);
int sceAppInstUtilTerminate(void);
int sceAppInstUtilAppInstallAll(void *);
int sceKernelLoadStartModule(const char *, size_t, const void *, uint32_t, void *, int *);
#define WEAK __attribute__((weak))
WEAK int sceSystemServiceGetAppIdOfRunningBigApp(void);
WEAK int sceKernelConvertUtcToLocaltime(time_t, time_t *, void *, int *);
WEAK int sceKernelGetAppInfo(pid_t, AppInfo *);
WEAK int sceSystemServiceParamGetInt(int, int *);
extern const unsigned char helper_blob[];
extern const unsigned int helper_blob_size;
}
using helper::Answer;
using helper::Message;
static constexpr uint16_t kControlPort = 9316; // held by the running copy; "quit" ends it
#define FOLDER "/data/screensaver"

static FILE *log_file;
static double seconds() {
    timespec t{};
    clock_gettime(CLOCK_MONOTONIC, &t);
    static const time_t start = t.tv_sec;
    return double(t.tv_sec - start) + double(t.tv_nsec) / 1e9;
}
__attribute__((format(printf, 1, 2))) static void note(const char *format, ...) {
    static int lines = 0;
    if (++lines > 5000) return; // it may run for days
    char text[512];
    va_list a;
    va_start(a, format);
    vsnprintf(text, sizeof text, format, a);
    va_end(a);
    for (FILE *f : {log_file, stdout}) if (f) { fprintf(f, "%9.2f  %s\n", seconds(), text); fflush(f); }
}
static void tell(const std::string &text) {
    note("NOTIFY %s", text.c_str());
    NotifyRequest r{};
    snprintf(r.message, 1024, "%s", text.c_str());
    sceKernelSendNotificationRequest(0, &r, sizeof r, 0);
}
static Shared shared; // with the menu
static std::string say(Saying what) { std::lock_guard g(shared.lock); return sayings[what][shared.spoken()]; }
static void tell(Saying what) { tell(say(Name) + "\n" + say(what)); }
static std::string when(double minutes) {
    if (minutes <= 0) return say(Off);
    char number[32], text[160];
    snprintf(number, sizeof number, "%g", minutes);
    snprintf(text, sizeof text, say(After).c_str(), number);
    return text;
}
static bool tell_menu(const std::string &text) { // a notification with a button that opens the menu
    using Send = int (*)(int, bool, const char *);
    static const Send send = [] {
        uint32_t lib = 0;
        for (const char *dir : {"/system/common/lib/", "/system/priv/lib/", "/system_ex/common_ex/lib/"}) {
            sceKernelLoadStartModule((std::string(dir) + "libSceNotification.sprx").c_str(), 0, nullptr, 0, nullptr, nullptr);
            if (!kernel_dynlib_handle(getpid(), "libSceNotification.sprx", &lib) && lib) return (Send)kernel_dynlib_dlsym(getpid(), lib, "sceNotificationSend");
        }
        return (Send) nullptr;
    }();
    const int r = send ? send(0xfe, true, menu_notice(say(Name), text, say(Open), kMenuPort).c_str()) : -1;
    note("menu notification: %x", (unsigned)r);
    return r >= 0;
}
static std::string read_file(const char *path) {
    std::string s;
    if (FILE *f = fopen(path, "rb")) {
        char b[4096];
        for (size_t n; s.size() < 4194304 && (n = fread(b, 1, sizeof b, f)) > 0;) s.append(b, n);
        fclose(f);
    }
    return s;
}

// ---- processes and titles ----
[[maybe_unused]] static long shell_pages; // memory of SceShellUI, in pages of 16 KB
template <class Visit> static void processes(Visit visit) {
    int mib[] = {CTL_KERN, KERN_PROC, KERN_PROC_PROC, 0};
    size_t n = 0;
    if (sysctl(mib, 4, nullptr, &n, nullptr, 0) || !n) return;
    n += 64 * sizeof(kinfo_proc);
    char *data = (char *)malloc(n);
    if (data && !sysctl(mib, 4, data, &n, nullptr, 0))
        for (size_t i = 0; i + sizeof(kinfo_proc) <= n;) {
            const auto *p = (kinfo_proc *)(data + i);
            if (p->ki_structsize < (int)sizeof(kinfo_proc)) break;
            visit(p->ki_pid, p->ki_comm);
            if (!strcmp(p->ki_comm, "SceShellUI")) shell_pages = (long)p->ki_rssize;
            i += (size_t)p->ki_structsize;
        }
    free(data);
}
static int shell_pid() {
    int pid = -1;
    processes([&](int p, const char *name) { if (!strcmp(name, "SceShellUI")) pid = p; });
    return pid;
}
static std::string title_of(int app) {
    std::string title;
    if (sceKernelGetAppInfo)
        processes([&](int p, const char *) {
            AppInfo a{};
            if (title.empty() && !sceKernelGetAppInfo(p, &a) && a.app_id == (uint32_t)app) title.assign(a.title_id, strnlen(a.title_id, 9));
        });
    return title;
}
static std::string sfo_category(const std::string &d) { // param.sfo of a PS4 title
    const auto u32 = [&](size_t at) { uint32_t v = 0; if (at + 4 <= d.size()) memcpy(&v, d.data() + at, 4); return v; };
    if (d.size() < 20 || memcmp(d.data(), "\0PSF", 4)) return "";
    for (uint32_t i = 0, n = u32(16); i < n && i < 256; i++) {
        const size_t entry = 20 + size_t(i) * 16, key = size_t(u32(8)) + (u32(entry) & 0xffff), value = size_t(u32(12)) + u32(entry + 12);
        if (key >= d.size() || value >= d.size()) break;
        if (!strcmp(d.c_str() + key, "CATEGORY")) return d.c_str() + value;
    }
    return "";
}
static bool is_video(const std::string &title) {
    long category = -1;
    std::string sfo;
    for (const char *root : {"/user/appmeta/", "/system_data/priv/appmeta/"}) {
        if (title.empty() || category >= 0 || !sfo.empty()) break;
        const std::string json = read_file((root + title + "/param.json").c_str());
        const size_t key = json.find("\"applicationCategoryType\"");
        if (key != std::string::npos) category = strtol(json.c_str() + json.find(':', key) + 1, nullptr, 10);
        else sfo = sfo_category(read_file((root + title + "/param.sfo").c_str()));
    }
    const bool video = is_video_app(category, sfo);
    note("title %s: category %ld%s%s, %s", title.empty() ? "unknown" : title.c_str(), category, sfo.empty() ? "" : " ", sfo.c_str(), video ? "video app" : "game");
    return video;
}

// ---- the helper ----
static const char kMissing[] = "functions are missing on this firmware";
static int channel = -1;
static uint32_t number;
static bool quiet; // no sound while the black screen is there
static Answer last;
static double heard;
static uint32_t time_of_day() {
    time_t t = time(nullptr), local = t;
    if (sceKernelConvertUtcToLocaltime) sceKernelConvertUtcToLocaltime(t, &local, nullptr, nullptr);
    return uint32_t(local % 86400);
}
static void send_message(Message m) {
    m.magic = helper::magic;
    m.build = HELPER_BUILD;
    m.number = ++number;
    m.day_seconds = time_of_day();
    m.quiet = quiet;
    send(channel, &m, sizeof m, MSG_DONTWAIT);
}
static Message command(helper::Command c) { Message m{}; m.command = c; return m; }
static bool receive() { // takes everything that is there; true: something came
    bool any = false;
    Answer a;
    for (ssize_t n; (n = recv(channel, &a, sizeof a, MSG_DONTWAIT)) == (ssize_t)sizeof a;) if (a.magic == helper::magic) { last = a; heard = seconds(); any = true; }
    return any;
}
static bool ask(helper::Command c, double timeout) { // waits for the answer to its own question, asks again each second
    const double end = seconds() + timeout;
    while (seconds() < end) {
        send_message(command(c));
        const uint32_t mine = number;
        for (int i = 0; i < 50 && seconds() < end; i++) { usleep(20000); if (receive() && last.number >= mine) return true; }
    }
    return false;
}
struct Rights { // for reading the memory of another process; given back at the end
    uint64_t own = kernel_get_ucred_authid(getpid());
    bool ok = own && !kernel_set_ucred_authid(getpid(), 0x4800000000010003ull);
    ~Rights() { if (ok) kernel_set_ucred_authid(getpid(), own); }
};
static bool load_helper(int pid, std::string &problem) {
    helper::Functions f{};
    static const unsigned char mark[16] = HELPER_MARK;
    memcpy(f.mark, mark, 16);
    uint32_t mono = 0;
    for (const char *library : {"libmonosgen-2.0.sprx", "libmonosgen-2.0.0.sprx"}) if (!mono) kernel_dynlib_handle(pid, library, &mono);
    for (unsigned i = 0; i < helper::function_count; i++) {
        const auto &w = helper::function_names[i];
        uint32_t handle = mono;
        if (*w.library && kernel_dynlib_handle(pid, w.library, &handle) < 0) handle = 0;
        intptr_t v = handle ? kernel_dynlib_dlsym(pid, handle, w.name) : 0;
        char nid[12]{};
        if (handle && !v && nid_encode(w.name, nid)) v = kernel_dynlib_resolve(pid, handle, nid);
        if (!v) { note("MISSING %s", w.name); if (i < helper::needed_functions) { problem = kMissing; return false; } }
        ((void **)((char *)&f + 16))[i] = (void *)v;
    }
    unsigned char *elf = (unsigned char *)malloc(helper_blob_size), *place = nullptr;
    if (!elf) { problem = "no memory"; return false; }
    memcpy(elf, helper_blob, helper_blob_size);
    int count = 0;
    for (unsigned i = 0; i + sizeof f <= helper_blob_size; i++) if (!memcmp(elf + i, mark, 16)) { place = elf + i; count++; }
    if (count != 1) { free(elf); problem = "helper damaged"; return false; }
    memcpy(place, &f, sizeof f);
    const auto r = common_fps::ps5::inject_shellui_stable(pid, elf, helper_blob_size);
    free(elf);
    note("loader: attached=%d loaded=%d thread=%d detached=%d rights restored=%d unresolved=%u %s", r.attached, r.elf_loaded, r.pthread_create_ok, r.detached, r.auth_restored,
         r.imports_unresolved, r.first_unresolved ? r.first_unresolved : "");
    if (r.elf_loaded && r.pthread_create_ok) return true;
    problem = "helper not loaded";
    return false;
}
static bool start_helper(int pid, std::string &problem) { // a helper stays until SceShellUI restarts, so use it again
    last = {};
    bool there = ask(helper::Report, 1.2);
    for (int i = 0; there && last.build != HELPER_BUILD && i < 10; i++) {
        note("helper: an older one (%08x) steps back", last.build);
        ask(helper::Retire, 0.5);
        usleep(300000);
        last = {};
        there = ask(helper::Report, 1.2);
    }
    if (there && last.build != HELPER_BUILD) { problem = "an older helper is in the way"; return false; }
    if (there) note("helper: already there");
    else if (!load_helper(pid, problem)) return false;
    else if (!ask(helper::Report, 4)) { problem = "helper silent"; return false; }
    if (!last.look_ended && !ask(helper::Look, 8)) { problem = "helper silent while looking"; return false; }
    note("helper: last step %s, looked=%u, controllers %u", helper::step_name(last.step), last.looked, last.pads);
    for (unsigned i = 0; i < helper::ItemCount; i++) if (last.missing >> i & 1) note("MISSING %s.%s", helper::wanted[i].type, helper::wanted[i].name);
    if (!last.looked) problem = kMissing;
    return last.looked;
}
// Where is the function that SceShellUI calls for each picture? Read from outside: a wrong address gives an error, not a crash.
static bool find_slot(int pid, uint64_t &slot, uint64_t &expected) {
    if (!ask(helper::Survey, 3) || !last.table || !last.code) return false;
    static uint64_t table[1024];
    size_t words = 0;
    int count = 0;
    {
        Rights rights;
        if (rights.ok) for (; words < 1024 && !mdbg_copyout(pid, (intptr_t)(last.table + words * 8), table + words, 512); words += 64) {}
    }
    for (size_t i = 0; i < words; i++) if (table[i] == last.code) { slot = last.table + i * 8; count++; }
    expected = last.code;
    const int protection = count ? kernel_get_vmem_protection(pid, (intptr_t)(slot & ~0x3fffull), 0x4000) : 0;
    note("entry %llx, found %d times, protection %d", (unsigned long long)slot, count, protection);
    if (count == 1 && !(slot & 7) && (protection & 3) == 3) return true;
    slot = 0;
    return false;
}

// Only one copy runs; a newly started one takes over, so that sending it again is always right
static int take_over() {
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(kControlPort);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    const int fd = socket(AF_INET, SOCK_DGRAM, 0);
    for (int i = 0; fd >= 0 && i < 50; i++) {
        if (!bind(fd, (sockaddr *)&a, sizeof a)) return fd;
        const int other = socket(AF_INET, SOCK_DGRAM, 0);
        if (other >= 0) { sendto(other, "quit", 4, MSG_DONTWAIT, (sockaddr *)&a, sizeof a); close(other); }
        usleep(100000);
    }
    return -1;
}
static bool write_file(const std::string &path, const void *data, size_t size) { // whole or not at all
    const std::string part = path + ".new";
    FILE *f = fopen(part.c_str(), "wb");
    if (!f) return false;
    const bool ok = fwrite(data, 1, size, f) == size;
    return !fclose(f) && ok && !rename(part.c_str(), path.c_str());
}
// ---- the tile ---- as in YT Music (src/homeapp.cpp), after Payload Manager and miami-ytradio
#define TILE_FOLDER "/user/app/SCRV00001"
static const char kTileDone[] = FOLDER "/tile";
static intptr_t install_function(const char *name) { // looked up at run time: 14.40 lacks one of them
    uint32_t lib = 0;
    char nid[12]{};
    return kernel_dynlib_handle(-1, "libSceAppInstUtil.sprx", &lib) || !nid_encode(name, nid) ? 0 : kernel_dynlib_resolve(-1, lib, nid);
}
static bool has_tile() { struct stat s{}; return !stat(TILE_FOLDER "/sce_sys/param.json", &s) && !stat(kTileDone, &s); }
static int change_tile(bool add) { // about 10 seconds; the new state
    const auto one = (int (*)(const char *, const char *, void *))install_function("sceAppInstUtilAppInstallTitleDir");
    const auto uninstall = (int (*)(const char *, int *))install_function("sceAppInstUtilAppUnInstall");
    int rc = -1;
    if (add) {
        const std::string json = tile_json(kMenuPort);
        mkdir(TILE_FOLDER, 0755);
        mkdir(TILE_FOLDER "/sce_sys", 0755);
        bool ok = write_file(TILE_FOLDER "/sce_sys/param.json", json.data(), json.size());
        for (unsigned i = 0; i < web_asset_count; i++) if (!strcmp(web_assets[i].name, "/icon512.png")) ok = write_file(TILE_FOLDER "/sce_sys/icon0.png", web_assets[i].data, web_assets[i].size) && ok;
        if (!ok) { note("tile: cannot write"); return TileFailed; }
    } else if (!uninstall) { note("tile: no function to remove it"); return TileFailed; }
    if ((rc = sceAppInstUtilInitialize())) { note("tile: initialize %08x", (unsigned)rc); return TileFailed; }
    int detail = 0;
    if (add) rc = one ? one(kTileId, "/user/app/", nullptr) : sceAppInstUtilAppInstallAll(nullptr); // the latter registers all folders again
    else rc = uninstall(kTileId, &detail); // only ever this one id
    sceAppInstUtilTerminate();
    note("tile: %s %08x", add ? one ? "added" : "added, with all folders" : "removed", (unsigned)rc);
    if (rc) return TileFailed;
    if (add) write_file(kTileDone, "1", 1); else unlink(kTileDone);
    return add ? HasTile : NoTile;
}
// ---- music ---- YT Music in the background would be muted as well, so the sound stays on while it plays
static std::atomic<bool> music_wanted{false};
static std::atomic<int> music{-1}; // -1 not known yet, 0 no music, 1 music
static bool plays(int port) { // it answers the console itself without a code
    const int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return false;
    timeval limit{};
    limit.tv_sec = 2;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof limit);
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &limit, sizeof limit);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(uint16_t(port));
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    std::string text;
    if (!connect(fd, (sockaddr *)&a, sizeof a)) {
        const std::string request = "GET /api/status HTTP/1.1\r\nHost: 127.0.0.1:" + std::to_string(port) + "\r\nConnection: close\r\n\r\n";
        send(fd, request.data(), request.size(), MSG_NOSIGNAL);
        char b[4096];
        for (ssize_t n; text.size() < 262144 && (n = recv(fd, b, sizeof b, 0)) > 0;) text.append(b, size_t(n));
    }
    close(fd);
    return music_state(text) == 1;
}
static void watch_music() {
    for (;; usleep(1500000)) {
        if (!music_wanted) { music = -1; continue; }
        const bool now = plays(9301) || plays(9303); // YT Music, and another player that answers the same way
        if (music != int(now)) note("music in the background: %s", now ? "yes" : "no");
        music = now;
    }
}

static std::vector<std::string> temp_folders() {
    std::vector<std::string> found;
    for (int i = 0; i < 4; i++) {
        const std::string folder = "/mnt/sandbox/NPXS40087_00" + std::to_string(i) + "/Temp";
        struct stat s{};
        if (!stat(folder.c_str(), &s) && S_ISDIR(s.st_mode)) found.push_back(folder);
    }
    return found;
}
static void put_pictures() { // into the /Temp of SceShellUI, which is on the SSD; without them there is only the clock
    unsigned good = 0, folders = 0;
    for (const std::string &folder : temp_folders()) {
        folders++;
        good = 0;
        for (unsigned k = 0; k < image_asset_count; k++) {
            const std::string path = folder + "/screensaver_" + image_assets[k].name + ".png";
            struct stat old{};
            if (!stat(path.c_str(), &old) && old.st_size == (off_t)image_assets[k].size && read_file(path.c_str()) == std::string((const char *)image_assets[k].data, image_assets[k].size)) { good++; continue; }
            good += write_file(path, image_assets[k].data, image_assets[k].size) && !chmod(path.c_str(), 0666);
        }
        note("%u of %u images in %s", good, image_asset_count, folder.c_str());
    }
    if (!folders) note("no folder for the images");
    for (const char *old : {"stars_a", "stars_b", "stars_c", "star_white", "star_warm", "star_blue", "flake_sharp", "flake_soft", "crystal_a", "crystal_b", "crystal_c", "snow_tile", "aurora_green", "aurora_teal", "aurora_violet", "ember", "glow"})
        for (int i = 0; i < 4; i++) unlink(("/mnt/sandbox/NPXS40087_00" + std::to_string(i) + "/Temp/screensaver_" + old + ".png").c_str()); // of our first version
    for (unsigned k = 0; k < image_asset_count; k++) unlink(("/system_tmp/scr_" + std::string(image_assets[k].name) + ".png").c_str()); // a test version put them there, and that folder is tiny
}
// ---- themes of the user ---- (own.h) in a thread of their own: reading and changing large pictures takes a while
#define THEMES FOLDER "/themes"
static std::atomic<uint32_t> own_ready{0};   // the images of this one are in /Temp
static std::atomic<bool> own_again{false};   // SceShellUI has restarted: look whether they are still there
static bool own_complete(uint32_t id) {
    const auto folders = temp_folders();
    for (const std::string &folder : folders) {
        const std::string data = read_file((folder + "/" + own_file_name(id)).c_str());
        scene::OwnTheme t;
        if (data.size() != sizeof t) return false;
        memcpy(&t, data.data(), sizeof t);
        if (t.id != id || !scene::usable(t)) return false;
        struct stat s{};
        const auto there = [&](int image) { return !stat((folder + "/" + own_image_name(id, scene::kOwnFirst + image)).c_str(), &s) && s.st_size > 0; };
        for (unsigned i = 0; i < t.pictures; i++) if (!there(int(i))) return false;
        for (unsigned l = 0; l < t.layers; l++) for (unsigned v = 0; v < t.layer[l].versions; v++) if (!there(scene::kOwnPictures + int(l) * scene::kOwnVersions + int(v))) return false;
    }
    return !folders.empty();
}
static void own_tidy(uint32_t keep) { // only one at a time stays in /Temp
    const std::string mine = own_file_name(keep).substr(0, 24);
    for (const std::string &folder : temp_folders()) if (DIR *d = opendir(folder.c_str())) {
        std::vector<std::string> old;
        while (const dirent *e = readdir(d)) if (!strncmp(e->d_name, "screensaver_own_", 16) && mine != std::string(e->d_name).substr(0, 24)) old.push_back(folder + "/" + e->d_name);
        closedir(d);
        for (const auto &path : old) unlink(path.c_str());
    }
}
static bool own_make(const std::string &folder, uint32_t id, std::string &unread) {
    unread.clear();
    if (own_complete(id)) return true;
    const double t = seconds();
    size_t bytes = 0;
    const auto folders = temp_folders();
    const bool ok = !folders.empty() && own_build(folder, id, [&](const std::string &name, const std::string &data) {
        bool good = !data.empty();
        for (const std::string &to : folders) good = write_file(to + "/" + name, data.data(), data.size()) && !chmod((to + "/" + name).c_str(), 0666) && good;
        bytes += data.size();
        return good;
    }, unread);
    note("own theme %08x: %s, %zu KB, %.1f s%s%s", (unsigned)id, ok ? "ready" : "FAILED", bytes / 1024, seconds() - t, unread.empty() ? "" : ", cannot read ", unread.c_str());
    if (ok) own_tidy(id);
    return ok;
}
static void *own_work(void *) {
    std::vector<OwnEntry> list;
    bool stick[8] = {};
    double scanned = -100, looked = -100;
    uint32_t failed = 0;
    for (;; usleep(300000)) {
        std::string remove, wanted;
        { std::lock_guard g(shared.lock); remove.swap(shared.own_remove); }
        if (!remove.empty()) { note("own theme removed: %d", own_remove(THEMES, remove)); scanned = -100; }
        if (seconds() - looked > 3) {
            looked = seconds();
            for (int i = 0; i < 8; i++) {
                const std::string path = "/mnt/usb" + std::to_string(i) + "/screensaver";
                struct stat s{};
                const bool there = !stat(path.c_str(), &s) && S_ISDIR(s.st_mode);
                if (there && !stick[i]) { // it has just been plugged in
                    const int n = own_import(path, THEMES);
                    note("USB stick %d: %d themes are new, %.1f s", i, n, seconds() - looked);
                    if (n) { char text[160]; snprintf(text, sizeof text, say(Copied).c_str(), n); tell(say(Name) + "\n" + text); }
                    scanned = -100;
                }
                stick[i] = there;
            }
        }
        if (seconds() - scanned > 10) {
            scanned = seconds();
            std::vector<OwnEntry> now = own_list(THEMES);
            bool same = now.size() == list.size();
            for (OwnEntry &e : now) {
                for (const OwnEntry &o : list) if (o.key == e.key && o.version == e.version) e.thumb = o.thumb;
                if (e.thumb.empty()) { same = false; e.thumb = own_thumb(THEMES "/" + e.folder); }
            }
            if (!same) {
                list = now;
                std::lock_guard g(shared.lock);
                shared.own = list;
                note("own themes: %zu", list.size());
            }
        }
        { std::lock_guard g(shared.lock); if (shared.settings.theme == scene::Own) wanted = shared.settings.own; }
        if (own_again.exchange(false)) own_ready = 0;
        if (wanted.empty()) continue;
        uint32_t id = 0;
        for (const OwnEntry &e : list) if (e.folder == wanted) id = e.version;
        std::string unread;
        int state = Shared::OwnReady;
        if (!id) { own_ready = 0; state = Shared::OwnFailed; }
        else if (id == own_ready) { std::lock_guard g(shared.lock); if (shared.settings.own == wanted) shared.own_state = state; continue; }
        else if (id == failed) state = Shared::OwnFailed;
        else {
            { std::lock_guard g(shared.lock); shared.own_state = Shared::OwnWorking; }
            const bool ok = own_make(THEMES "/" + wanted, id, unread);
            own_ready = ok ? id : 0;
            failed = ok ? 0 : id;
            state = ok ? Shared::OwnReady : Shared::OwnFailed;
            std::lock_guard g(shared.lock);
            if (shared.settings.own == wanted) shared.own_unread = unread;
        }
        std::lock_guard g(shared.lock);
        if (shared.settings.own == wanted) shared.own_state = state;
    }
}
static void own_start() {
    mkdir(THEMES, 0777);
    pthread_attr_t a;
    pthread_t thread;
    pthread_attr_init(&a);
    pthread_attr_setstacksize(&a, 2 << 20); // the usual one could be too small for reading pictures
    if (pthread_create(&thread, &a, own_work, nullptr)) note("own themes: no thread"); else pthread_detach(thread);
    pthread_attr_destroy(&a);
}
static Message show_message(const Settings &s, uint64_t slot, uint64_t expected) {
    static uint32_t turn = uint32_t(time(nullptr));
    turn++;
    Message m = command(helper::Show);
    m.slot = slot;
    m.expected = expected;
    m.own = own_ready;
    m.theme = uint32_t(s.theme == kChanging ? 1 + turn % (scene::ThemeCount - 1) : s.theme == scene::Own && !m.own ? int(scene::Stars) : s.theme); // stars until the user's one is ready
    m.clock = uint32_t(m.theme == scene::Clock && !s.clock ? 24 : s.clock); // "clock only" has one
    m.brightness = uint32_t(s.brightness);
    m.oled = s.oled;
    m.seed = turn * 2654435761u;
    return m;
}
static void note_speed() {
    note("drawn in front of %u, draw count %u, sound %s (%x)", last.front, last.draw_count, last.muted ? "off" : "on", last.mute_result);
    note("theme drawn: %u images, made in %.1f ms, %u steps, %.2f ms each, longest %.1f ms, removed in %.1f ms%s", last.boxes, last.make_us / 1e3, last.steps, last.steps ? last.step_us / 1e3 / last.steps : 0,
         last.step_max_us / 1e3, last.remove_us / 1e3, last.missing >> 63 ? ", IMAGES MISSING" : "");
}

#ifdef SOAK
extern const Asset soak_assets[]; // the pictures of a theme as a user would make it, see tools/build.sh
extern const unsigned soak_asset_count;
static bool soak_own(uint64_t slot, uint64_t expected, int pid) { // pictures of different sizes that change every five seconds
    const std::string folder = FOLDER "/soak";
    mkdir(folder.c_str(), 0777);
    bool ok = true;
    for (unsigned i = 0; i < soak_asset_count; i++) ok = write_file(folder + "/" + soak_assets[i].name, soak_assets[i].data, soak_assets[i].size) && ok;
    std::string unread;
    const bool made = ok && own_make(folder, 0x50a4, unread);
    own_remove(FOLDER, "soak");
    if (!made) return false;
    own_ready = 0x50a4;
    Settings s;
    s.theme = scene::Own;
    shell_pid();
    note("own theme: SceShellUI uses %ld MB before", shell_pages / 64);
    send_message(show_message(s, slot, expected));
    const double t = seconds();
    bool stayed = false;
    for (int i = 0; seconds() - t < 38; i++) {
        usleep(100000);
        ask(helper::Report, 0.2);
        if (seconds() - t > 2) stayed = (i == 0 || stayed || seconds() - t < 2.3) && last.state == helper::Shown;
        if (i % 40 == 39) { shell_pid(); note("own theme: %.0f s, state %u, %u images, %ld MB, longest step %.1f ms", seconds() - t, last.state, last.boxes, shell_pages / 64, last.step_max_us / 1e3); }
    }
    ask(helper::Hide, 1);
    const double h = seconds();
    while (seconds() - h < 2 && last.hooked) { usleep(20000); ask(helper::Report, 0.2); }
    note_speed();
    own_tidy(0);
    const bool good = stayed && !(last.missing >> 63) && last.boxes > 900 && last.state == helper::Gone && shell_pid() == pid;
    note("own theme: %s, %ld MB after", good ? "GOOD" : "WRONG", shell_pages / 64);
    return good;
}
#endif
int main() {
    syscall(SYS_thr_set_name, -1, "Screensaver.elf"); // for the list of processes, or it is just "payload.elf". Payload Manager only lists names with .elf
    signal(SIGPIPE, SIG_IGN); // the PC may stop listening to the log at any time
    seconds();
    const int control = take_over();
    int id = 1;
    if (sceSystemServiceParamGetInt && !sceSystemServiceParamGetInt(1, &id)) shared.language = console_language(id);
    if (control < 0) { tell(NotStarted); return 1; }
    mkdir(FOLDER, 0777);
    log_file = fopen(FOLDER "/log.txt", "w");
    static const char path[] = FOLDER "/settings.txt", old_path[] = FOLDER "/einstellungen.txt"; // the name up to version 1.1.0
    std::string file = read_file(path);
    if (file.empty()) {
        const std::string before = read_file(old_path);
        file = settings_text(parse_settings(before)); // the defaults if there is no old file
        const bool ok = write_file(path, file.data(), file.size());
        if (!before.empty()) note("settings taken over from the old file: %s", ok && !rename(old_path, FOLDER "/settings.old.txt") ? "ok" : "it could not be moved");
    }
    Settings settings = parse_settings(file);
    { std::lock_guard g(shared.lock); shared.settings = settings; }
    note("screensaver, firmware %08x, helper %08x, %g minutes, language %d of the console, %s", kernel_get_fw_version(), (unsigned)HELPER_BUILD, settings.minutes, id, theme_text(settings).c_str());
    put_pictures();
    channel = socket(AF_INET, SOCK_DGRAM, 0);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(helper::port);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (channel < 0 || connect(channel, (sockaddr *)&a, sizeof a) || !sceSystemServiceGetAppIdOfRunningBigApp) { tell(NoSupport); return 1; }
    int pid = shell_pid();
    std::string problem;
    if (pid <= 0 || !start_helper(pid, problem)) { note("not started: %s", pid <= 0 ? "no SceShellUI" : problem.c_str()); tell(problem == kMissing ? NoSupport : NotStarted); return 1; }
#ifdef SOAK // tools/build.sh soak: each theme for six seconds, then ten quick rounds. In the home menu or over a game; every second round is silent
    {
        uint64_t slot = 0, expected = 0;
        const double until = seconds() + 2;
        while (!last.front && seconds() < until) { usleep(100000); ask(helper::Report, 0.2); }
        const uint32_t front = last.front;
        if (!place(helper::at_home(front), sceSystemServiceGetAppIdOfRunningBigApp())) { tell("Test: nothing in front"); return 1; }
        note("in front: %u (1 game, 2 home menu, 3 system)", front);
        if (!find_slot(pid, slot, expected)) { tell("Test: no safe entry"); return 1; }
        tell("Test: 150 s");
        sleep(6);
        constexpr int themes = scene::ThemeCount;
        int good = 0, rounds = 0;
#ifdef ONLY // one theme: its number
        rounds = ONLY - 1;
#endif
        for (; rounds < themes + 10 && shell_pid() == pid; rounds++) {
            const bool quick = rounds >= themes;
            Settings s;
            s.theme = quick ? 1 + rounds % (scene::ThemeCount - 1) : (rounds + 1) % scene::ThemeCount;
            s.oled = !quick && s.theme == scene::Clock;
            quiet = rounds & 1;
            const double t = seconds();
            send_message(show_message(s, slot, expected));
            while (seconds() - t < 2 && last.state != helper::Shown) { usleep(20000); ask(helper::Report, 0.2); }
            const bool came = last.state == helper::Shown;
            const double shown = seconds() - t;
            while (came && seconds() - t < (quick ? 0.7 : 6.5) && last.state == helper::Shown) { usleep(100000); ask(helper::Report, 0.2); }
            const bool stayed = last.state == helper::Shown, sound = last.muted == uint32_t(quiet) && !last.mute_result, drawn = quick || last.draw_count > 0;
            const double h = seconds();
            ask(helper::Hide, 1);
            while (seconds() - h < 2 && (last.hooked || last.muted)) { usleep(20000); ask(helper::Report, 0.2); }
            uint64_t now = 0;
            { Rights rights; if (rights.ok) mdbg_copyout(pid, (intptr_t)slot, &now, 8); }
            note("round %d %s: shown=%d after %.2f, stayed=%d, gone after %.2f, calls %u, state %u, failed step %s, entry back %d", rounds + 1, theme_text(s).c_str(), came, shown, stayed, seconds() - h, last.frames, last.state,
                 helper::step_name(last.failed_step), now == expected);
            note("silent %d, sound right: %d, sound back: %d, on the screen: %d", quiet, sound, !last.muted, drawn);
            note_speed();
            shell_pid();
            note("SceShellUI uses %ld MB", shell_pages / 64);
            good += came && stayed && sound && !last.muted && drawn && !(last.missing >> 63) && (last.boxes > 0 || s.theme == scene::Clock) && now == expected && last.state == helper::Gone;
            if (last.state == helper::Failed) break;
#ifdef ONLY
            tell("Test: OK");
            return 0;
#endif
            usleep(400000);
        }
        quiet = false;
        ask(helper::Hide, 1);
        if (last.state != helper::Failed && shell_pid() == pid) good += soak_own(slot, expected, pid);
        note("RESULT %d of %d, SceShellUI still the same: %d", good, scene::ThemeCount + 11, shell_pid() == pid);
        tell("Test: " + std::to_string(good) + " / " + std::to_string(scene::ThemeCount + 11));
        return 0;
    }
#endif
    static const char muted_mark[] = FOLDER "/muted"; // the sound is off because of us
    rename(FOLDER "/stumm", muted_mark); // its name up to version 1.1.0
    struct stat mark{};
    if (!stat(muted_mark, &mark)) { // the last copy could not switch it on again
        const bool ok = ask(helper::Loud, 2);
        note("sound was still off, now on: %d, %x", ok && !last.muted, last.mute_result);
        if (ok && !last.muted) unlink(muted_mark);
    }
    std::thread(watch_music).detach();
    own_start();
    shared.tile = has_tile() ? HasTile : NoTile;
    const bool menu = menu_start(shared);
    if (!menu || !tell_menu(when(settings.minutes))) tell(say(Name) + "\n" + when(settings.minutes));

    Automatic automatic;
    automatic.previous = automatic.last_input = seconds();
    uint64_t slot = 0, expected = 0;
    uint32_t inputs = last.inputs, state = last.state, muted = 0;
    double file_checked = 0, asked = 0, drawn = -1000, preview_until = 0;
    int failures = 0, restarts = 0, app = 0, where = 0;
    std::string title;
    bool may = false, video = false, input_seen = false;
    for (;;) {
        usleep(50000);
        const double t = seconds();
        char order[8];
        const auto n = recv(control, order, sizeof order, MSG_DONTWAIT);
        if (n == 4 && !memcmp(order, "quit", 4)) { ask(helper::Hide, 1); note("a newer copy takes over"); break; }

        bool menu_changed, preview;
        int tile_wish;
        {
            std::lock_guard g(shared.lock);
            menu_changed = shared.changed;
            preview = shared.preview;
            shared.changed = shared.preview = false;
            tile_wish = shared.tile_wish;
            shared.tile_wish = 0;
            if (shared.tile == TileBusy) automatic.not_before = std::max(automatic.not_before, t + 1); // one thing at a time
            shared.title = title;
            if (shared.opened) note("menu opened");
            shared.opened = 0;
#ifdef TRACE
            for (const std::string &t : shared.trace) note("page: %s", t.c_str());
            shared.trace.clear();
#endif
            if (menu_changed) settings = shared.settings;
            if (t < preview_until && settings.theme == scene::Own && shared.own_state == Shared::OwnWorking) { automatic.last_input = t; preview_until = t + 60; } // wait for it
        }
        if (menu_changed) {
            file = settings_text(settings);
            if (!write_file(path, file.data(), file.size())) note("the settings file cannot be written");
            note("menu: %s, %g minutes, oled %d, brightness %d, clock %d, videos %d, home %d, quiet %d, language %s", theme_text(settings).c_str(), settings.minutes, settings.oled, settings.brightness, settings.clock, settings.videos, settings.home, settings.quiet, settings.language.empty() ? "auto" : settings.language.c_str());
            may = allowed(settings, title, video);
            file_checked = t;
        } else if (t - file_checked > 5) {
            file_checked = t;
            const std::string now = read_file(path);
            if (!now.empty() && now != file) {
                file = now;
                settings = parse_settings(file);
                { std::lock_guard g(shared.lock); shared.settings = settings; }
                may = allowed(settings, title, video);
                tell(say(Name) + "\n" + when(settings.minutes));
            }
        }
        if (tile_wish) std::thread([add = tile_wish == 1] {
            const int now = change_tile(add);
            std::lock_guard g(shared.lock);
            shared.tile = now;
        }).detach();
        if (preview) { preview_until = t + 60; automatic.last_input = t; automatic.not_before = 0; note("preview wanted"); }
        if (t - asked > 0.2) { asked = t; send_message(command(helper::Report)); }
        receive();

        if (t - heard > 4) { // silent: did SceShellUI restart?
            const int now = shell_pid();
            if (now == pid || now <= 0) { if (t - heard < 4.1) note("helper: silent"); continue; }
            note("SceShellUI has restarted (%d -> %d), %.0f seconds after the last drawing", pid, now, t - drawn);
            if (t - drawn < 15 || ++restarts > 3) { tell(Restarted); break; }
            sleep(20); // let it settle
            pid = shell_pid();
            slot = 0;
            put_pictures();
            own_again = true;
            if (pid <= 0 || !start_helper(pid, problem)) { note("not started again: %s", problem.c_str()); tell(Restarted); break; }
            if (!stat(muted_mark, &mark)) ask(helper::Loud, 2);
            inputs = last.inputs;
            input_seen = false;
            continue;
        }
        const bool input = last.inputs != inputs;
        inputs = last.inputs;
        input_seen |= input; // before the first black screen, one input has to have arrived: proof that it can be ended
        const bool on_screen = last.state == helper::Wanted || last.state == helper::Drawing || last.state == helper::Shown;
        if (on_screen) drawn = t;
        if (last.state != state) {
            state = last.state;
            note("state %u, step %s, pictures %u, shown %u times", state, helper::step_name(last.step), last.frames, last.shows);
            if (state == helper::Shown) failures = 0;
            if (state == helper::Gone || state == helper::Failed) { note_speed(); preview_until = 0; }
            if (state == helper::Failed) {
                note("FAILED at %s", helper::step_name(last.failed_step));
                automatic.not_before = t + 60;
                slot = 0;
                if (++failures == 5) { tell(CannotDraw); break; }
            }
        }
        const int now_app = sceSystemServiceGetAppIdOfRunningBigApp();
        if (now_app != app) {
            app = now_app;
            title = app > 0 ? title_of(app) : "";
            video = app > 0 && is_video(title);
            may = allowed(settings, title, video);
            note("app in front: %08x %s", (unsigned)app, app <= 0 ? "" : may ? "(allowed)" : "(never here)");
        }
        const bool home = helper::at_home(last.front);
        const int now_where = place(home, app);
        if (now_where != where) { where = now_where; note("now in the %s", home ? "home menu" : where ? "app" : "nothing"); }
        music_wanted = settings.quiet && (on_screen || t - automatic.last_input > 2);
        quiet = music_wanted && music == 0;
        if (last.muted != muted) {
            muted = last.muted;
            note("sound %s, %x", muted ? "off" : "on", last.mute_result);
            if (muted) write_file(muted_mark, "1", 1); else unlink(muted_mark);
        }
        const auto action = automatic.step(t, input, where, (home ? settings.home : may) || t < preview_until, last.pads > 0 && input_seen, on_screen, t < preview_until ? 4 / 60.0 : settings.minutes);
        if (t < preview_until && on_screen) preview_until = t + 5; // it may stay
        if (action == Automatic::Hide) send_message(command(helper::Hide));
        if (action == Automatic::Show && !last.hooked) {
            if (!slot && !find_slot(pid, slot, expected)) { note("no safe entry"); automatic.not_before = t + 30; continue; }
            note("nobody there for %.0f seconds: %s", t - automatic.last_input, theme_text(settings).c_str());
            send_message(show_message(settings, slot, expected));
            asked = t;
            drawn = t;
            automatic.not_before = t + 2; // until the answer is there
        }
    }
    if (log_file) fclose(log_file);
    return 0;
}
