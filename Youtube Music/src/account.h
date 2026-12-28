// SPDX-License-Identifier: GPL-3.0-or-later
// The YouTube account: signing in with a code (Google's device flow for TVs) and the pages read with it.
#pragma once
#include "source.h"
#include <functional>
#include <string>
#include <vector>

void account_init(const std::string &token_path);
// {"signed_in": true, "state": "...", "code": "...", "url": "...", "error": "..."}, without the token
std::string account_json();
bool account_signed_in();
void account_login(); // in the background; account_json() then shows the code and where to type it
// Only forgets the account here. It is not revoked at Google: it belongs to "YouTube on TV", so that could also sign out
// the user's TVs.
void account_logout();
std::string account_token(); // renewed when it gets old; empty when signed out or that failed

// YouTube's raw answer for a page (field "browseId") or its next part ("continuation"); empty on failure
std::string account_browse(const std::string &field, const std::string &value);
bool account_add_to_playlist(const std::string &playlist, const std::string &video, std::string &error);
struct AccountPlaylist { std::string id, title, subtitle, thumb; };
std::vector<AccountPlaylist> account_playlists(std::string &error); // of YouTube Music, not the video playlists of YouTube
// The songs of a playlist, private ones and "LM" (Liked Music) too. page() gets all songs so far (false = stop).
bool account_playlist(const std::string &token, const std::string &id, std::string &name, std::string &error,
                      const std::function<bool(const std::vector<Track> &)> &page);
std::string public_playlist_name(const std::string &id); // without an account; empty when not found
