// SPDX-License-Identifier: GPL-3.0-or-later
// Songs from YouTube: their sound, playlists, search and similar songs. After miami-ytradio.
#pragma once
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

constexpr size_t kListMax = 2000; // songs of one list, and of the queue
constexpr int kListPages = 400;   // only so that a list without an end stops some time
struct Track { std::string id, title, artist, length{}; };
std::string track_json(const Track &t); // [id, title, artist, length]

// A recording can start before the download finishes. It comes in pieces: first the one the player reads, then the
// ones after it, in the background.
struct Remote;
int64_t remote_size(Remote &r);
// Waits for the piece at pos, but not once stop() is true. The number of bytes, < 0 = failed
int remote_read(Remote &r, int64_t pos, uint8_t *out, int n, const std::function<bool()> &stop);
int remote_retry(Remote &r); // after a failure: see Song::retry

struct Song {
    Track track;
    std::vector<unsigned char> bytes; // the whole file, or
    std::shared_ptr<Remote> remote;   // audio loaded in pieces
    std::string error;
    double length_s = 0;
    int retry = 0; // not ready: for how many seconds trying again is worth it (0 = the song itself cannot be played)
    bool ready() const { return !bytes.empty() || remote; }
};
// Gives up as soon as generation is no longer expected.
Song source_song(const Track &track, const std::atomic<unsigned> &generation, unsigned expected);

// value itself when it can be the id of a song or list, otherwise empty
std::string source_id(const std::string &value);
// General YouTube results with no music metadata: only channels marked as music.
bool music_channel(const std::string &name);
// Reads a playlist page by page: page() gets all songs so far (false = stop). Goes on until there are more than kListMax. Signed in, through the account (private
// playlists too), otherwise anonymously. name = the playlist's title. true with an error = only the first part is there.
bool source_playlist(const std::string &id, std::string &name, std::string &error, const std::function<bool(const std::vector<Track> &)> &page);
// At most 20 songs, no live streams or very long videos
struct Found { std::string id, title, artist, thumb; };
std::vector<Found> source_search(const std::string &query, std::string &error);
// What YouTube plays after this song: at most 25, none live, 1 to 12 minutes long
std::vector<Track> source_related(const std::string &id);
// Adds the song to Liked Music
bool source_like(const std::string &id, std::string &error);
