// SPDX-License-Identifier: GPL-3.0-or-later
// The console mutes the sound of a background payload, but not the sound of SceShellUI.
// So a small worker inside SceShellUI (vendor/shell, from n-zik-ps5) plays the PCM it receives
// over a local connection. That way the music goes on over any game.
#include "audio_out.h"
#include "../vendor/shell/host.hpp"
#include "audio_level.h"
#include "yt/log.hpp"
#include <chrono>
#include <mutex>
#include <sys/socket.h>
#include <unistd.h>

namespace {
using Clock = std::chrono::steady_clock;
shell::Host *host;
std::function<void(bool, const std::string &)> tell;
std::mutex control; // commands to the worker come from the player and, on exit, from the control thread
bool usable, started, leaving;
bool lost; // the worker does not answer
int fd = -1, failures;
AudioLevel level;
constexpr int kMode = shell::Source; // a silent system music source, the default in n-zik-ps5

// SceShellUI can start anew while the console runs, and the worker is gone with it. The new one gets a worker too, but
// only once it has settled, and not again and again: maybe it does not take it well.
constexpr int kSettled = 20, kReloads = 3;
int reloads, seen_pid;
Clock::time_point seen_since, next_look;

void drop() { if (fd >= 0) close(fd); fd = -1; }
bool send_all(const char *p, size_t n) {
    while (n) {
        const ssize_t k = send(fd, p, n, MSG_NOSIGNAL);
        if (k <= 0) return false;
        p += k; n -= size_t(k);
    }
    return true;
}
void load_worker() {
    std::string info;
    {
        std::lock_guard<std::mutex> l(control);
        if (leaving) return;
        usable = host->start(info);
        lost = !usable;
    }
    tell(usable, info);
}
bool worker_there() { // false = there is none right now
    const auto now = Clock::now();
    if (now < next_look) return false;
    long age = 0;
    const int pid = shell::shell_pid(&age);
    if (pid == host->loaded_pid()) { lost = false; return usable; }
    next_look = now + std::chrono::seconds(1);
    if (pid != seen_pid) {
        seen_pid = pid;
        seen_since = now;
        yt::log::line("audio: SceShellUI is a new process (%d)", pid);
        drop();
        started = false;
    }
    const bool settled = age >= kSettled || now - seen_since >= std::chrono::seconds(kSettled); // the clock may have been set
    if (pid <= 0 || reloads >= kReloads || !settled) return false;
    reloads++;
    failures = 0;
    load_worker();
    return usable;
}
} // namespace

void audio_start(std::function<void(bool, const std::string &)> report) {
    tell = std::move(report);
    host = new shell::Host; // lives until the process ends
    load_worker();
}
bool audio_write(const int16_t *pcm, size_t frames) {
    if ((lost || !started) && !worker_there()) return false;
    if (!started) {
        { std::lock_guard<std::mutex> l(control); if (leaving) return false; host->command(shell::Pcm, kMode); }
        started = true;
        usleep(300000); // the worker reads commands every 100 ms
        for (int i = 0; i < 50 && fd < 0; ++i) { fd = host->connect_pcm(); if (fd < 0) usleep(100000); }
        level.dropped();
    }
    if (fd < 0) { fd = host->connect_pcm(); level.dropped(); }
    if (fd >= 0 && send_all(reinterpret_cast<const char *>(pcm), frames * 4)) { failures = 0; level.wrote(frames); return true; } // a full buffer sets the pace
    drop();
    if (++failures >= 3) { // the worker closed its output: set it up again
        shell::Status s;
        if (host->status(s)) yt::log::line("audio: restart (open %08x output %08x playing %d)", s.rc_open, s.rc_output, s.playing);
        else yt::log::line("audio: worker does not answer");
        started = false; failures = 0; lost = true;
    }
    return false;
}
size_t audio_unheard() { return started && fd >= 0 ? level.frames() : 0; }
void audio_flush() {
    if (!started) return;
    drop();
    fd = host->connect_pcm(); // a new connection makes the worker drop everything old
    level.dropped();
}
void audio_idle() {
    if (!started) return;
    drop(); started = false;
    std::lock_guard<std::mutex> l(control);
    if (!leaving) host->command(shell::Stop, kMode);
}
void audio_shutdown() {
    std::lock_guard<std::mutex> l(control);
    if (leaving) return;
    leaving = true;
    if (!usable) return;
    host->command(shell::Stop, shell::Direct);
    usleep(1500000); // time to close before the heartbeat ends
}
