// SPDX-License-Identifier: GPL-3.0-or-later
// After miami-ytradio. YouTube accepts this kind of sign-in only from its TV client, whose pages consist of tiles.
#include "account.h"
#include "catalog.h"
#include "console.h"
#include "json.h"
#include "lang.h"
#include "retry.h"
#include "yt/auth.hpp"
#include "yt/http.hpp"
#include "yt/log.hpp"
#include <chrono>
#include <memory>
#include <mutex>
#include <set>
#include <thread>

namespace {
using Clock = std::chrono::steady_clock;

std::mutex auth_mutex; // auth and the access token; held during network calls. Always taken before state_mutex
std::unique_ptr<yt::Auth> auth;
std::string bearer;
Clock::time_point bearer_since;

std::mutex state_mutex; // what the page shows; never held during a network call
bool signed_in = false;
Said state;
std::string code, url, error;
unsigned flow = 0; // goes up when a sign-in starts or is dropped

Said signed_in_state() { // under auth_mutex
    return auth->saved() ? Said{"Angemeldet", "Signed in"}
                         : Said{"Angemeldet, aber nur bis YT Music beendet wird: Diese Konsole kann die Anmeldung nicht verschlüsselt speichern", "Signed in, but only until YT Music ends: this console cannot store the sign-in encrypted"};
}
void warn_if_not_saved(const Said &s) { if (!auth->saved()) console_notify(std::string("YT Music: ") + s.text()); } // under auth_mutex
void show(const Said &s, const std::string &why = {}) { state = s; error = why; code.clear(); url.clear(); } // under state_mutex

// ---------------------------------------------------------------- requests
yt::http::Response tv_post(const std::string &token, const char *what, const std::string &fields) {
    const std::string body = std::string("{\"context\":{\"client\":{\"clientName\":\"TVHTML5\",\"clientVersion\":\"7.20260707.07.00\",\"hl\":\"") + ui_code() +
        "\",\"deviceMake\":\"Sony\",\"deviceModel\":\"PS5\"}}," + fields + "}";
    return yt::http::post_json(std::string("https://www.youtube.com/youtubei/v1/") + what + "?prettyPrint=false",
        {{"Content-Type", "application/json"},
         {"User-Agent", "Mozilla/5.0 (ChromiumStylePlatform) Cobalt/25.lts.30.1034943-gold (unlike Gecko), Unknown_TV_Unknown_0/Unknown (Unknown, Unknown)"},
         {"Authorization", "Bearer " + token}}, body, 15);
}
yt::http::Response tv_browse(const std::string &token, const std::string &field, const std::string &value) {
    return tv_post(token, "browse", json_quote(field) + ":" + json_quote(value));
}
std::string failure(const yt::http::Response &r) {
    return std::string(L("YouTube antwortete ", "YouTube answered ")) + std::to_string(r.status) + (r.error.empty() ? "" : " (" + r.error + ")");
}

// ---------------------------------------------------------------- tiles
std::string without_vl(const std::string &id) { return id.rfind("VL", 0) == 0 ? id.substr(2) : id; }
std::string line_text(yyjson_val *item) { return json::text(json::at(item, {"lineItemRenderer", "text"})); }

Track track_of(yyjson_val *tile) { // without an id when it is not a song
    Track t;
    t.id = json::str(json::at(tile, {"onSelectCommand", "watchEndpoint", "videoId"}));
    if (t.id.size() != 11) return {};
    yyjson_val *info = json::at(tile, {"metadata", "tileMetadataRenderer"});
    t.title = json::text(yyjson_obj_get(info, "title"));
    if (t.title.empty()) t.title = t.id;
    yyjson_val *line = yyjson_arr_get_first(yyjson_obj_get(info, "lines"));
    t.artist = line_text(yyjson_arr_get_first(json::at(line, {"lineRenderer", "items"})));
    t.length = json::text(yyjson_obj_get(json::first(yyjson_obj_get(tile, "header"), "thumbnailOverlayTimeStatusRenderer"), "text"));
    if (t.length.find(':') == std::string::npos) t.length.clear();
    return t;
}
AccountPlaylist playlist_of(yyjson_val *tile) { // without an id when it is not a playlist
    AccountPlaylist p;
    if (json::str(yyjson_obj_get(tile, "contentType")) != "TILE_CONTENT_TYPE_PLAYLIST") return p;
    p.id = without_vl(json::str(json::at(tile, {"onSelectCommand", "browseEndpoint", "browseId"})));
    if (p.id.empty()) p.id = json::str(json::at(tile, {"onSelectCommand", "watchPlaylistEndpoint", "playlistId"}));
    yyjson_val *info = json::at(tile, {"metadata", "tileMetadataRenderer"});
    p.title = json::text(yyjson_obj_get(info, "title"));
    size_t i, n, k, count;
    yyjson_val *line, *item;
    yyjson_arr_foreach(yyjson_obj_get(info, "lines"), i, n, line) yyjson_arr_foreach(json::at(line, {"lineRenderer", "items"}), k, count, item) {
        const std::string s = line_text(item);
        if (!s.empty()) p.subtitle += (p.subtitle.empty() ? "" : " \xc2\xb7 ") + s;
    }
    p.thumb = json::str(yyjson_obj_get(yyjson_arr_get_first(json::at(tile, {"header", "tileHeaderRenderer", "thumbnail", "thumbnails"})), "url"));
    return p;
}
// A mix ("RD..." and a song) has no page of its own, only the queue that YouTube would play
std::vector<Track> mix_tracks(const std::string &token, const std::string &id) {
    std::vector<Track> tracks;
    for (const char *params : {",\"params\":\"wAEB\"", ""}) {
        const auto r = tv_post(token, "next", "\"playlistId\":" + json_quote(id) + params);
        const json::Doc d(r.body);
        if (!r.http_ok()) continue;
        std::set<std::string> seen;
        for (auto &e : json::all(d.root(), {"playlistPanelVideoWrapperRenderer"})) {
            const Track t = track_of(json::at(e.second, {"primaryRenderer", "tileRenderer"}));
            if (!t.id.empty() && seen.insert(t.id).second) tracks.push_back(t);
        }
        if (!tracks.empty()) break;
    }
    return tracks;
}

// ---------------------------------------------------------------- signing in
void sign_in(unsigned mine) {
    const auto expired = Said{"Der Code ist abgelaufen: fordere einen neuen an", "The code expired: ask for a new one"};
    yt::DeviceCode device;
    {
        std::lock_guard<std::mutex> a(auth_mutex);
        if (!auth) return;
        device = auth->begin();
    }
    {
        std::lock_guard<std::mutex> l(state_mutex);
        if (flow != mine) return;
        if (!device.ok()) return show(Said{"Kein Code von Google erhalten", "Could not get a code"}, device.error);
        state = Said{"Code eingeben", "Enter the code"};
        code = device.user_code;
        url = device.verification_url;
    }
    for (int i = 0; i < 200; i++) {
        std::this_thread::sleep_for(std::chrono::seconds(device.interval_s > 0 ? device.interval_s : 5));
        { std::lock_guard<std::mutex> l(state_mutex); if (flow != mine) return; }
        std::string why;
        yt::Poll answer;
        Said done;
        {
            std::lock_guard<std::mutex> a(auth_mutex);
            answer = auth->poll(device, &why);
            if (answer == yt::Poll::done) {
                bool wanted;
                { std::lock_guard<std::mutex> l(state_mutex); wanted = flow == mine; }
                if (!wanted) return auth->sign_out(); // signed out while Google was answering: do not store it after all
                bearer = auth->access_token(); bearer_since = Clock::now(); done = signed_in_state(); warn_if_not_saved(done);
            }
        }
        if (answer == yt::Poll::done) catalog_forget_account(); // before the page hears of it and asks for the home page again
        std::lock_guard<std::mutex> l(state_mutex);
        if (flow != mine) return;
        switch (answer) {
        case yt::Poll::pending: break;
        case yt::Poll::slow_down: device.interval_s += 5; break;
        case yt::Poll::done: signed_in = true; yt::log::line("account: signed in"); return show(done);
        case yt::Poll::denied: return show(Said{"Zugriff verweigert", "Access denied"});
        case yt::Poll::expired: return show(expired);
        case yt::Poll::failed: return show(Said{"Anmeldung fehlgeschlagen", "Could not sign in"}, why);
        }
    }
    std::lock_guard<std::mutex> l(state_mutex);
    if (flow == mine) show(expired);
}
} // namespace

void account_init(const std::string &token_path) {
    std::lock_guard<std::mutex> a(auth_mutex);
    std::lock_guard<std::mutex> l(state_mutex);
    auth = std::make_unique<yt::Auth>(token_path);
    signed_in = auth->signed_in();
    state = signed_in ? signed_in_state() : Said{"Nicht angemeldet", "Signed out"};
    if (signed_in) warn_if_not_saved(state);
}
std::string account_json() {
    std::lock_guard<std::mutex> l(state_mutex);
    return std::string("{\"signed_in\":") + (signed_in ? "true" : "false") + ",\"state\":" + json_quote(state.text()) + ",\"code\":" + json_quote(code) +
        ",\"url\":" + json_quote(url) + ",\"error\":" + json_quote(error) + "}";
}
bool account_signed_in() { std::lock_guard<std::mutex> l(state_mutex); return signed_in; }
void account_login() {
    std::lock_guard<std::mutex> l(state_mutex);
    show(Said{"Code wird bei Google angefordert", "Asking Google for a code"});
    std::thread(sign_in, ++flow).detach();
}
void account_logout() {
    { std::lock_guard<std::mutex> l(state_mutex); flow++; } // first: a sign-in that is just being finished is dropped
    {
        std::lock_guard<std::mutex> a(auth_mutex);
        if (auth) auth->sign_out();
        bearer.clear();
        std::lock_guard<std::mutex> l(state_mutex);
        signed_in = false;
        show(Said{"Nicht angemeldet", "Signed out"});
    }
    yt::log::line("account: signed out on the console");
}
std::string account_token() {
    std::lock_guard<std::mutex> a(auth_mutex);
    if (!auth || !auth->signed_in()) return {};
    if (!bearer.empty() && Clock::now() - bearer_since < std::chrono::minutes(45)) return bearer;
    std::string why;
    const bool ok = auth->refresh(&why);
    bearer = ok ? auth->access_token() : std::string();
    bearer_since = Clock::now();
    if (!ok) yt::log::line("account: refresh failed: %s", why.c_str());
    std::lock_guard<std::mutex> l(state_mutex);
    signed_in = auth->signed_in();
    error = ok ? std::string() : why;
    state = ok ? signed_in_state() : signed_in ? Said{"Die Sitzung konnte nicht erneuert werden", "Could not renew the session"}
                                                             : Said{"Die Sitzung ist abgelaufen: bitte neu anmelden", "The session expired: sign in again"};
    return bearer;
}

std::string account_browse(const std::string &field, const std::string &value) {
    const std::string token = account_token();
    if (token.empty()) return {};
    const auto r = tv_browse(token, field, value);
    yt::log::line("account browse%s: http %ld, %zu bytes", field == "browseId" ? "" : " (more)", long(r.status), r.body.size());
    return r.http_ok() ? r.body : std::string();
}
bool account_add_to_playlist(const std::string &playlist, const std::string &video, std::string &why) {
    const std::string token = account_token();
    if (token.empty()) { why = L("Melde dich zuerst bei YouTube an", "Sign in to YouTube first"); return false; }
    const auto r = tv_post(token, "browse/edit_playlist", "\"playlistId\":" + json_quote(without_vl(playlist)) +
        ",\"actions\":[{\"action\":\"ACTION_ADD_VIDEO\",\"addedVideoId\":" + json_quote(video) + ",\"dedupeOption\":\"DEDUPE_OPTION_CHECK\"}]");
    const json::Doc d(r.body);
    const std::string status = json::str(yyjson_obj_get(d.root(), "status"));
    yt::log::line("add to playlist: http %ld %s", long(r.status), status.c_str());
    if (r.http_ok() && status == "STATUS_SUCCEEDED") return true;
    why = r.http_ok() ? std::string(L("Der Song ist schon in dieser Playlist", "The song is already in this playlist"))
                      : L("YouTube hat das abgelehnt", "YouTube refused it") + (" (" + std::to_string(r.status) + ")");
    return false;
}
std::vector<AccountPlaylist> account_playlists(std::string &why) {
    std::vector<AccountPlaylist> out;
    const std::string token = account_token();
    if (token.empty()) { why = L("Nicht angemeldet", "Signed out"); return out; }
    const auto r = tv_browse(token, "browseId", "FEmusic_liked_playlists");
    if (!r.http_ok()) { why = failure(r); return out; }
    const json::Doc d(r.body);
    std::set<std::string> seen{"", "WL"}; // "WL" = Watch Later
    for (auto &e : json::all(d.root(), {"tileRenderer"})) {
        const AccountPlaylist p = playlist_of(e.second);
        if (seen.insert(p.id).second && !p.title.empty()) out.push_back(p);
    }
    return out;
}
bool account_playlist(const std::string &token, const std::string &id, std::string &name, std::string &why, const std::function<bool(const std::vector<Track> &)> &page) {
    std::vector<Track> tracks;
    std::set<std::string> seen, tokens;
    std::string next;
    for (int i = 0; i < kListPages && tracks.size() <= kListMax; i++) {
        yt::http::Response r;
        if (i) with_retries([&] { r = tv_browse(token, "continuation", next); return r.http_ok(); });
        else r = tv_browse(token, "browseId", "VL" + id);
        const json::Doc d(r.body);
        if (!r.http_ok() || !d.root()) {
            if (i) { why = L("Die Liste ist unvollständig: Die Verbindung zu YouTube ist abgebrochen", "The list is incomplete: the connection to YouTube broke off"); return true; } // what is there so far still counts
            if (id.rfind("RD", 0) == 0) tracks = mix_tracks(token, id);
            if (!tracks.empty()) { page(tracks); return true; }
            why = r.http_ok() ? L("Ungültige Antwort von YouTube", "Invalid answer from YouTube") : failure(r);
            return false;
        }
        if (!i) name = json::text(yyjson_obj_get(json::first(d.root(), "entityMetadataRenderer"), "title"));
        const size_t before = tracks.size();
        for (auto &e : json::all(d.root(), {"tileRenderer"})) {
            const Track t = track_of(e.second);
            if (!t.id.empty() && seen.insert(t.id).second) tracks.push_back(t);
        }
        if (tracks.empty()) { why = L("Die Playlist ist leer oder YouTube hat sie nicht geliefert", "The playlist is empty or YouTube did not return it"); return false; }
        if (tracks.size() > before && !page(tracks)) return true;
        next = json::continuation(d.root());
        if (next.empty() || !tokens.insert(next).second) break;
    }
    return true;
}
std::string public_playlist_name(const std::string &id) {
    const auto r = yt::http::post_json("https://www.youtube.com/youtubei/v1/browse?prettyPrint=false",
        {{"Content-Type", "application/json"},
         {"User-Agent", "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/138.0.0.0 Safari/537.36"}},
        std::string("{\"context\":{\"client\":{\"clientName\":\"WEB\",\"clientVersion\":\"2.20260114.08.00\",\"hl\":\"") + ui_code() + "\"}},\"browseId\":" + json_quote("VL" + id) + "}", 10);
    const json::Doc d(r.body);
    if (!r.http_ok()) return {};
    const std::string name = json::str(json::at(d.root(), {"metadata", "playlistMetadataRenderer", "title"}));
    return name.empty() ? json::str(json::at(d.root(), {"microformat", "microformatDataRenderer", "title"})) : name;
}
