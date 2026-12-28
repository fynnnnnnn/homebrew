// SPDX-License-Identifier: GPL-3.0-or-later
// Queue and playback. Every function may be called from any thread.
#pragma once
#include "source.h"
#include <string>

namespace player {
// Folder for the settings; loads the last queue (paused) and starts the player thread.
void start(const std::string &data_dir);
// A new queue from index on (or shuffled). The result belongs to extend, for lists that are still loading.
unsigned play(const std::vector<Track> &tracks, const std::string &name, size_t index, bool shuffled);
bool extend(unsigned token, const std::vector<Track> &tracks); // false = something else is playing by now
std::vector<Track> history(); // recently played, newest first
std::string queue_page();     // the queue as JSON
enum class Where { now, next, end };
// In a full queue the songs played longest ago make room. false = none was played yet, so there is no room at the end
bool add(const Track &track, Where where);
// next prev pause resume seek volume shuffle repeat endless notify play remove clear like. false = unknown
// id: the song the page showed at that place of the queue (play, remove). The queue may have changed since.
bool action(const std::string &name, int value, const std::string &id = {});
// JSON for the web page, without the queue (rev tells when that changed)
std::string status(const std::string &extra);
void save_now();
} // namespace player

