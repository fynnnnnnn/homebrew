#pragma once
#include <string>
#include <vector>
#include <atomic>
#include <functional>
struct Track{std::string id,title,artist,length{};};
#include <memory>
#include <cstdint>
// vi-ytm 1.0.6: a long recording (a full radio station) is not downloaded whole before it plays: it comes in 1 MB pieces,
// the piece the player reads first (its start position), then the rest in the background (Remote, source.cpp)
struct Remote;
int64_t remote_size(Remote &r);
int remote_read(Remote &r,int64_t pos,uint8_t *out,int n,const std::function<bool()> &stop);   // waits for that piece, but not once stop() is true; <0 = failed
int remote_retry(Remote &r);   // after a failure: Song::retry
struct Song{Track track;std::vector<unsigned char> bytes;std::shared_ptr<Remote> remote;std::string error;double length_s=0;
 int retry=0;   // not ready: the fault is the connection, so trying again is worth it for this many seconds (0 = the song itself)
 bool ready() const{return !bytes.empty()||remote;}};
std::string source_id(const std::string &value,const std::string &key);
// Reads a playlist page by page: page() gets all songs so far after each page (false = stop). Signed in, through the
// account (private playlists too); otherwise anonymously. name = the playlist's title (empty for a single song).
bool source_playlist(const std::string &value,std::string &name,std::string &error,const std::function<bool(const std::vector<Track>&)> &page);
// Songs YouTube answers a search with (at most 20; no live streams or very long videos). Signed in, through the account
// token; anonymously when that fails.
struct Found{std::string id,title,artist,thumb;};
std::vector<Found> source_search(const std::string &query,std::string &error);
Song source_song(const Track &track,const std::atomic<unsigned> &generation,unsigned expected);
// vi-ytm 1.0.6: songs YouTube plays after this one (the "next" answer; endless radio), at most 25, none live
// long_form: the song was a long recording (a full radio station): then long ones follow (other stations); otherwise
// only song-length videos (1 to 12 minutes), so talk / video essays from the related list don't get in
std::vector<Track> source_related(const std::string &id,bool long_form);
// vi-ytm 1.0.6: "like" through the signed-in account (adds the song to Liked Music); false + error when signed out
bool source_like(const std::string &id,std::string &error);
