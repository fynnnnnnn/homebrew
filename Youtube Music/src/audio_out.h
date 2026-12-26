// SPDX-License-Identifier: GPL-3.0-or-later
// Where the sound goes: S16 stereo, 48 kHz. Only the player thread calls write/flush/idle.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

// Starts the output. info describes firmware and state (also after a failure).
bool audio_start(std::string &info);
// Blocks at the pace of the playback. false = not possible right now, try again later.
bool audio_write(const int16_t *pcm, size_t frames);
// Drops what is still queued (pause, seek, next song).
void audio_flush();
// Nothing to play for a while: release the output.
void audio_idle();
// Before exiting: close the output so that a new copy can take over.
void audio_shutdown();
