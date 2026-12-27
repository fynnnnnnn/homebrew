// SPDX-License-Identifier: GPL-3.0-or-later
// Pages of YouTube Music (home, explore, library, artists, search) and track lists (playlist, album) as JSON
// for the web page. With an account, home and library come through the TV client; the rest needs no sign-in.
#pragma once
#include "source.h"
#include <memory>
#include <string>
#include <vector>

// id: "home", "library", "library:albums" ... or a browseId of YouTube Music; params as YouTube delivers them
std::string catalog_page(const std::string &id, const std::string &params);
// filter: "" (songs), albums, artists, playlists
std::string catalog_search(const std::string &query, const std::string &filter, bool &found);
// The artists of a song as [[name, page id], ...]; empty when YouTube Music has no page for them
std::string catalog_artists(const std::string &video);
// Songs similar to one song, without the song itself
std::vector<Track> catalog_radio(const std::string &id);

// A track list loads page by page in the background; list_json returns the tracks from position from on.
std::string list_json(const std::string &id, size_t from, bool reload);
struct ListState { std::string title; std::vector<Track> tracks; bool done = false, failed = false; }; // failed: not all songs are there
bool list_state(const std::string &id, ListState &out);
void list_open(const std::string &id, bool reload); // loads it unless it is there and fresh

void catalog_forget_list(const std::string &id); // it changed: load it again next time
void catalog_forget_all(); // after a change of the language
void catalog_forget_account(); // after signing in or out: load the personal pages again
