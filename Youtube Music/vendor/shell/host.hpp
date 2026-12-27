// SPDX-License-Identifier: GPL-3.0-or-later
// Host side of the ShellUI audio worker: resolves the console functions inside ShellUI,
// injects the worker, keeps it alive with a heartbeat and serves its silent WAV.
#pragma once
#include "protocol.hpp"
#include <atomic>
#include <string>

namespace shell {
int shell_pid(long* age_s = nullptr); // of SceShellUI, -1 when it does not run

class Host {
public:
    // Injects the worker. Again, when SceShellUI is a new process: see loaded_pid(). `info` describes firmware, exports and the injection, for the UI/log.
    bool start(std::string& info);
    int loaded_pid() const { return pid; } // the SceShellUI the last start() was for
    void command(int action, int ownership);
    bool status(Status& out) const;
    bool has(Fn f) const { return request.fn[f] != 0; }
    // A fresh PCM connection to the worker (each one starts a new stream). -1 if not there.
    int connect_pcm() const;
    ~Host();

private:
    Request request;
    std::uint64_t seq = 0;
    int pid = -1;
    bool serving = false, beating = false; // the threads run
    std::atomic<bool> quitting{false};
    static void* heartbeat(void*);
    static void* wav_server(void*);
};
}
