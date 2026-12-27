// SPDX-License-Identifier: GPL-3.0-or-later
// Any audio file FFmpeg knows (here: AAC and Opus) to S16 stereo, 48 kHz.
#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

using PcmSink = std::function<bool(const int16_t *pcm, size_t frames)>; // false = stop
// Reads n bytes from position pos on: the number of bytes, 0 = end, < 0 = failed
using ByteReader = std::function<int(int64_t pos, uint8_t *out, int n)>;

// true once the file was played to its end. false without an error text: the sink stopped it.
// start_s > 0 begins there; *started_at tells where it really began (0 when seeking failed: then the caller has to drop
// the frames before the start itself).
bool decode_audio(int64_t size, const ByteReader &read, const PcmSink &sink, std::string &error, double start_s, double *started_at);
