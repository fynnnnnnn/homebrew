// SPDX-License-Identifier: GPL-3.0-or-later
// YT Music for PS5 (.elf, no kstuff / ShadowMount needed): start and exit.
#include "access.h"
#include "account.h"
#include "api.h"
#include "audio_out.h"
#include "catalog.h"
#include "console.h"
#include "covers.h"
#include "files.h"
#include "homeapp.h"
#include "lang.h"
#include "net_compat.h"
#include "player.h"
#include "web.h"
#include "yt/log.hpp"
#include <chrono>
#include <cstring>
#include <curl/curl.h>
#include <thread>
#ifndef VI_YTM_HOST
#include <ps5/kernel.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

namespace {
constexpr int kControlPort = 9318; // UDP, only over 127.0.0.1
#ifdef VI_YTM_HOST
const std::string kData = "ytmusic-data";
#else
const std::string kData = "/data/ytmusic";
#endif

void wait_ms(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

// Only one copy runs. A new one asks the old one to leave, so sending the payload again replaces the old version.
void listen_for_successor(int fd) {
    for (;;) {
        char b[16];
        const auto n = recvfrom(fd, b, sizeof b, 0, nullptr, nullptr);
        if (n < 0) wait_ms(100);
        if (n != 4 || memcmp(b, "quit", 4)) continue;
        yt::log::line("quit: a newer copy takes over");
        player::save_now();
        audio_shutdown();
        _exit(0);
    }
}
int replace_older_copy() { // the control socket, -1 = the old copy does not leave
    int fd = web::open_socket(SOCK_DGRAM, kControlPort, true);
    if (fd >= 0) return fd;
    const int s = (int)socket(AF_INET, SOCK_DGRAM, 0);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(kControlPort);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    for (int i = 0; i < 80 && fd < 0; i++) {
        if (i % 20 == 0) sendto(s, "quit", 4, 0, (sockaddr *)&a, sizeof a);
        wait_ms(100);
        fd = web::open_socket(SOCK_DGRAM, kControlPort, true);
    }
    sock_close(s);
    return fd;
}
int listen_http() {
    for (int i = 0; i < 50; i++) {
        const int fd = web::open_socket(SOCK_STREAM, kHttpPort, false);
        if (fd >= 0) return listen(fd, 16) ? -1 : fd;
        wait_ms(100);
    }
    return -1;
}
void open_log() {
    // Logs up to 1.5 named searches, songs and the address: start over once
    if (load_file(kData + "/log-clean").empty()) {
        remove((kData + "/ytmusic.log").c_str());
        store_file(kData + "/log-clean", "1");
    }
    yt::log::open((kData + "/ytmusic.log").c_str());
#ifndef VI_YTM_HOST
    yt::log::line("YT Music %s, firmware %08x", kVersion, kernel_get_fw_version());
#endif
}
void start_audio() {
    audio_start([](bool ok, const std::string &info) {
        api_audio(ok, info);
        yt::log::line("audio: %s (%s)", ok ? "ready" : "FAILED", info.c_str());
        if (!ok) console_notify(L("YT Music: keine Tonausgabe möglich: ", "YT Music: no audio output: ") + info);
    });
}
void announce() { // with autoload the network may not be up yet: wait up to a minute
    std::string ip;
    for (int i = 0; i < 60 && (ip = web::lan_ip()).empty(); i++) wait_ms(1000);
    std::string where = "http://" + (ip.empty() ? std::string("<PS5-IP>") : ip) + ":" + std::to_string(kHttpPort);
    if (access_needed()) where += std::string("  \xc2\xb7  ") + L("Code: ", "Code: ") + access_code();
    if (!api_card(L("Am Handy: ", "On your phone: ") + where)) console_notify(L("YT Music läuft: ", "YT Music is running: ") + where);
}
void load_first_pages() { // ready before anyone looks
    for (const char *id : {"home", "library", "library:playlists", "FEmusic_explore", "FEmusic_moods_and_genres"}) catalog_page(id, "");
}
} // namespace

int main() {
#ifndef VI_YTM_HOST
    syscall(SYS_thr_set_name, -1, "YT Music.elf"); // for the list of processes, or it is just "payload.elf". Payload Manager only lists names with .elf
#endif
    net_init();
    make_dir(kData);
    api_start(kData);
    const int control = replace_older_copy();
    if (control < 0) { console_notify(L("YT Music: Eine andere Kopie läuft noch und reagiert nicht. Bitte PS5 neu starten.", "YT Music: another copy is running and does not answer. Please restart the PS5.")); return 1; }
    open_log();
    const int http = listen_http();
    if (http < 0) { console_notify(L("YT Music: Port 9301 ist belegt.", "YT Music: port 9301 is busy.")); return 2; }
    curl_global_init(CURL_GLOBAL_DEFAULT);
    account_init(kData + "/auth.json");
    access_init(kData + "/access.txt");
    home_app_check(kHttpPort);
    std::thread(listen_for_successor, control).detach();
    start_audio();
    player::start(kData);
    covers_start(kData + "/covers");
    std::thread(load_first_pages).detach();
    std::thread(announce).detach();
    web::serve(http, api_answer);
}
