// SPDX-License-Identifier: GPL-3.0-or-later
// The console mutes the sound of a background payload, but not the sound of SceShellUI.
// So a small worker inside SceShellUI (vendor/shell, from n-zik-ps5) plays the PCM it receives
// over a local connection. That way the music goes on over any game.
#include "audio_out.h"
#include "../vendor/shell/host.hpp"
#include "yt/log.hpp"
#include <mutex>
#include <sys/socket.h>
#include <unistd.h>

namespace {
shell::Host *host;
std::mutex control;      // commands to the worker come from the player and, on exit, from the control thread
bool usable, started;
int fd = -1, failures;
constexpr int kMode = shell::Source; // a silent system music source, the default in n-zik-ps5

void drop() { if (fd >= 0) close(fd); fd = -1; }
bool send_all(const char *p, size_t n) {
    while (n) {
        const ssize_t k = send(fd, p, n, MSG_NOSIGNAL);
        if (k <= 0) return false;
        p += k; n -= size_t(k);
    }
    return true;
}
} // namespace

bool audio_start(std::string &info) {
    host = new shell::Host; // lives until the process ends
    usable = host->start(info);
    return usable;
}
bool audio_write(const int16_t *pcm, size_t frames) {
    if (!usable) return false;
    if (!started) {
        { std::lock_guard<std::mutex> l(control); if (!usable) return false; host->command(shell::Pcm, kMode); }
        started = true;
        usleep(300000); // the worker reads commands every 100 ms
        for (int i = 0; i < 50 && fd < 0; ++i) { fd = host->connect_pcm(); if (fd < 0) usleep(100000); }
    }
    if (fd < 0) fd = host->connect_pcm();
    if (fd >= 0 && send_all(reinterpret_cast<const char *>(pcm), frames * 4)) { failures = 0; return true; } // a full buffer sets the pace
    drop();
    if (++failures >= 3) { // the worker closed its output: set it up again
        shell::Status s;
        if (host->status(s)) yt::log::line("audio: restart (open %08x output %08x playing %d)", s.rc_open, s.rc_output, s.playing);
        else yt::log::line("audio: worker does not answer");
        started = false; failures = 0;
    }
    return false;
}
void audio_flush() {
    if (!started) return;
    drop();
    fd = host->connect_pcm(); // a new connection makes the worker drop everything old
}
void audio_idle() {
    if (!started) return;
    drop(); started = false;
    std::lock_guard<std::mutex> l(control);
    host->command(shell::Stop, kMode);
}
void audio_shutdown() {
    std::lock_guard<std::mutex> l(control);
    if (!usable) return;
    usable = false;
    host->command(shell::Stop, shell::Direct);
    usleep(1500000); // time to close before the heartbeat ends
}
