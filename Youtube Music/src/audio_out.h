// SPDX-License-Identifier: GPL-3.0-or-later
// Where the sound goes: S16 stereo, 48 kHz. Only the player thread calls write/flush/idle/unheard.
#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

// Starts the output. report gets the result, and again when the output had to be set up anew later. info describes
// firmware and state (also after a failure).
void audio_start(std::function<void(bool ok, const std::string &info)> report);
// Blocks at the pace of the playback. false = not possible right now, try again later.
bool audio_write(const int16_t *pcm, size_t frames);
// About how many of the written frames were not heard yet: audio_flush would drop them.
size_t audio_unheard();
// Drops what is still queued (pause, seek, next song).
void audio_flush();
// Nothing to play for a while: release the output.
void audio_idle();
// Before exiting: close the output so that a new copy can take over.
void audio_shutdown();
