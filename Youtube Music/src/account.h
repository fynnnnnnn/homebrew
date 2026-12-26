#pragma once
// YouTube account (TV device-flow sign-in) and the pages read with it: the user's YouTube Music library playlists and a
// playlist's songs with artist and the playlist's own name. Signed out, playlists are read anonymously (source.cpp).
#include <functional>
#include <string>
#include <vector>
#include "source.h"

struct AccountPlaylist{std::string id,title,subtitle,thumb;};

void account_init(const std::string &token_path);
// {"signed_in":bool,"state":"...","code":"...","url":"...","error":"..."} (no token in it)
std::string account_json();
// starts the device flow in the background: account_json() then shows the code to type at the URL
void account_login();
// vi-ytm 2.1: the last sign-in failed (no code from Google, or the sign-in itself): the page shows what to check
bool account_failed();
// forgets the account on the console (no revoke: the grant is the "YouTube on TV" one, shared with the user's TVs)
void account_logout();
// a valid access token, refreshed when it is older than 45 min; empty when signed out or the refresh failed
std::string account_token();
// the raw answer of the TV client to a page (field "browseId") or its next part (field "continuation"); empty on failure
std::string account_browse(const std::string &field,const std::string &value);
// adds a song to one of the user's own playlists; false with a readable error otherwise
bool account_add_to_playlist(const std::string &playlist,const std::string &video,std::string &error);
// the playlists of the YouTube Music library, without video playlists that are only saved on YouTube
std::vector<AccountPlaylist> account_playlists(std::string &error);
// a playlist through the signed-in TV client (private ones and "LM" too); page() gets the songs so far after each page,
// name the playlist's title. Returns false with error set when the first page fails.
bool account_playlist(const std::string &token,const std::string &id,std::string &name,std::string &error,
                      const std::function<bool(const std::vector<Track>&)> &page);
// the title of a public playlist, read anonymously (WEB); empty when not found
std::string public_playlist_name(const std::string &id);
// vi-ytm 2.0: a podcast (its playlist id): true with its name and square cover when YouTube Music has it as a podcast
bool podcast_info(const std::string &id,std::string &name,std::string &cover);
// podcasts YouTube Music finds for a search (id = the podcast's playlist id, artist = who makes it, thumb = cover)
std::vector<Found> podcast_search(const std::string &query,std::string &error);
