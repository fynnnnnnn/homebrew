// SPDX-License-Identifier: GPL-3.0-or-later
#include "catalog.h"
#include "account.h"
#include "covers.h"
#include "json.h"
#include "lang.h"
#include "player.h"
#include "retry.h"
#include "yt/http.hpp"
#include "yt/log.hpp"
#include <algorithm>
#include <chrono>
#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <thread>

namespace {
using namespace json;
using Clock = std::chrono::steady_clock;
constexpr auto kFresh = std::chrono::minutes(10);
constexpr Clock::duration kFailed = std::chrono::seconds(5);

// The picture that is at least want pixels wide, otherwise the largest
std::string image(yyjson_val *holder, int want) {
    yyjson_val *thumbs = nullptr;
    if (yyjson_val *t = first(holder, "thumbnail")) thumbs = yyjson_obj_get(t, "thumbnails") ? yyjson_obj_get(t, "thumbnails") : at(t, {"musicThumbnailRenderer", "thumbnail", "thumbnails"});
    std::string best;
    size_t i, n;
    yyjson_val *x;
    yyjson_arr_foreach(thumbs, i, n, x) {
        best = str(yyjson_obj_get(x, "url"));
        if (yyjson_get_num(yyjson_obj_get(x, "width")) >= want) break;
    }
    if (best.rfind("//", 0) == 0) best = "https:" + best;
    return best.rfind("https://", 0) == 0 ? best : std::string();
}

// ---------------------------------------------------------------- requests
yt::http::Response ask(const char *what, const std::string &fields) {
    const std::string body = std::string("{\"context\":{\"client\":{\"clientName\":\"WEB_REMIX\",\"clientVersion\":\"1.20260114.01.00\",\"hl\":\"") + ui_code() + "\"}}," + fields + "}";
    return yt::http::post_json(std::string("https://music.youtube.com/youtubei/v1/") + what + "?prettyPrint=false",
        {{"Content-Type", "application/json"},
         {"User-Agent", "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/138.0.0.0 Safari/537.36"},
         {"Origin", "https://music.youtube.com"}, {"Referer", "https://music.youtube.com/"}}, body, 12);
}
std::string failure(const yt::http::Response &r) {
    return std::string(L("YouTube antwortete ", "YouTube answered ")) + std::to_string(r.status) + (r.error.empty() ? "" : " (" + r.error + ")");
}

// ---------------------------------------------------------------- cards and shelves
struct Item { std::string type, id, params, title, sub, thumb, len; long color = -1; };
struct Shelf { std::string title, strap, more_id, more_params, kind; std::vector<Item> items; };

bool is_length(const std::string &s) {
    if (s.size() < 4 || s.find(':') == std::string::npos) return false;
    for (char c : s) if ((c < '0' || c > '9') && c != ':') return false;
    return true;
}
void browse_target(const std::string &id, Item &it) {
    if (id.rfind("MPRE", 0) == 0) { it.type = "album"; it.id = id; }
    else if (id.rfind("VL", 0) == 0) { it.type = "playlist"; it.id = id.substr(2); }
    else if (id.rfind("UC", 0) == 0 || id.rfind("MPLAUC", 0) == 0) { it.type = "artist"; it.id = id.rfind("MPLA", 0) == 0 ? id.substr(4) : id; }
    else if (id.rfind("FEmusic", 0) == 0) { it.type = "page"; it.id = id; }
}
void target(yyjson_val *nav, Item &it) {
    if (!nav) return;
    if (yyjson_val *b = yyjson_obj_get(nav, "browseEndpoint")) { it.params = str(yyjson_obj_get(b, "params")); browse_target(str(yyjson_obj_get(b, "browseId")), it); }
    else if (yyjson_val *w = yyjson_obj_get(nav, "watchEndpoint")) { it.id = str(yyjson_obj_get(w, "videoId")); it.type = it.id.size() == 11 ? "song" : ""; }
    else if (yyjson_val *p = yyjson_obj_get(nav, "watchPlaylistEndpoint")) { it.id = str(yyjson_obj_get(p, "playlistId")); it.type = it.id.empty() ? "" : "playlist"; }
}
// Music pages also carry user videos and podcasts. Some older replies omit the type.
// Only trust unmarked items on music pages or when the TV feed identifies a music channel.
bool music_video(yyjson_val *nav, bool unmarked) {
    const std::string type = str(at(nav, {"watchEndpoint", "watchEndpointMusicSupportedConfigs", "watchEndpointMusicConfig", "musicVideoType"}));
    if (type.empty()) return unmarked;
    return type == "MUSIC_VIDEO_TYPE_ATV" || type == "MUSIC_VIDEO_TYPE_OMV" || type == "MUSIC_VIDEO_TYPE_OFFICIAL_SOURCE_MUSIC";
}
Item card(yyjson_val *v) { // musicTwoRowItemRenderer
    Item it;
    yyjson_val *nav = yyjson_obj_get(v, "navigationEndpoint");
    target(nav, it);
    if (it.type == "song" && !music_video(nav, true)) return {};
    it.title = text(yyjson_obj_get(v, "title"));
    it.sub = text(yyjson_obj_get(v, "subtitle"));
    it.thumb = image(yyjson_obj_get(v, "thumbnailRenderer"), 220);
    return it;
}
Item row(yyjson_val *v, bool in_list = false) { // keep the contents of a playlist the user opened
    Item it;
    yyjson_val *play = at(v, {"overlay", "musicItemThumbnailOverlayRenderer", "content", "musicPlayButtonRenderer", "playNavigationEndpoint"});
    yyjson_val *nav = yyjson_obj_get(v, "navigationEndpoint");
    it.id = str(at(v, {"playlistItemData", "videoId"}));
    if (it.id.empty()) it.id = str(at(play, {"watchEndpoint", "videoId"}));
    if (nav) target(nav, it);
    else it.type = it.id.size() == 11 ? "song" : "";
    if (!in_list && it.type == "song" && (!music_video(nav, true) || !music_video(play, true))) return {};
    yyjson_val *cols = yyjson_obj_get(v, "flexColumns");
    it.title = text(at(yyjson_arr_get(cols, 0), {"musicResponsiveListItemFlexColumnRenderer", "text"}));
    size_t i, n;
    yyjson_val *r;
    yyjson_arr_foreach(at(yyjson_arr_get(cols, 1), {"musicResponsiveListItemFlexColumnRenderer", "text", "runs"}), i, n, r) {
        const std::string t = str(yyjson_obj_get(r, "text"));
        if (is_length(t)) { it.len = t; continue; }
        it.sub += t;
    }
    static const std::string dot = " \xe2\x80\xa2 ";
    if (it.sub.size() >= dot.size() && it.sub.compare(it.sub.size() - dot.size(), dot.size(), dot) == 0) it.sub.erase(it.sub.size() - dot.size());
    const std::string fixed = text(at(yyjson_arr_get_first(yyjson_obj_get(v, "fixedColumns")), {"musicResponsiveListItemFixedColumnRenderer", "text"}));
    if (is_length(fixed)) it.len = fixed;
    it.thumb = image(v, 60);
    return it;
}
Item tile(yyjson_val *v) { // tileRenderer of the TV client
    Item it;
    target(yyjson_obj_get(v, "onSelectCommand"), it);
    if (str(yyjson_obj_get(v, "contentType")) == "TILE_CONTENT_TYPE_PLAYLIST") { // the TV starts mixes right away; here they open as a playlist
        const std::string list = str(at(v, {"onSelectCommand", "watchEndpoint", "playlistId"}));
        if (!list.empty()) { it.type = "playlist"; it.id = list; }
    }
    yyjson_val *md = at(v, {"metadata", "tileMetadataRenderer"});
    // The signed-in TV feed can include ordinary videos from YouTube watch history.
    // Check the main target only. A mix can also have a videoId for its first song.
    if (it.type == "song") {
        yyjson_val *line = yyjson_arr_get_first(yyjson_obj_get(md, "lines"));
        yyjson_val *part = yyjson_arr_get_first(at(line, {"lineRenderer", "items"}));
        const auto channel = text(at(part, {"lineItemRenderer", "text"}));
        if (!music_video(yyjson_obj_get(v, "onSelectCommand"), music_channel(channel))) return {};
    }
    it.title = text(yyjson_obj_get(md, "title"));
    size_t i, n, j, k;
    yyjson_val *line, *part;
    yyjson_arr_foreach(yyjson_obj_get(md, "lines"), i, n, line) yyjson_arr_foreach(at(line, {"lineRenderer", "items"}), j, k, part) {
        const std::string t = text(at(part, {"lineItemRenderer", "text"}));
        if (!t.empty() && t != "\xe2\x80\xa2") it.sub += (it.sub.empty() ? "" : " \xe2\x80\xa2 ") + t;
    }
    it.len = text(yyjson_obj_get(first(yyjson_obj_get(v, "header"), "thumbnailOverlayTimeStatusRenderer"), "text"));
    if (!is_length(it.len)) it.len.clear();
    it.thumb = image(yyjson_obj_get(v, "header"), 220);
    return it;
}
void items_of(yyjson_val *holder, Shelf &s) {
    for (auto &e : all(holder, {"musicTwoRowItemRenderer", "musicResponsiveListItemRenderer", "musicNavigationButtonRenderer", "tileRenderer"})) {
        Item it;
        if (e.first == "musicTwoRowItemRenderer") it = card(e.second);
        else if (e.first == "musicResponsiveListItemRenderer") { it = row(e.second); if (s.kind.empty()) s.kind = "songs"; }
        else if (e.first == "tileRenderer") it = tile(e.second);
        else {
            target(yyjson_obj_get(e.second, "clickCommand"), it);
            it.title = text(yyjson_obj_get(e.second, "buttonText"));
            if (yyjson_val *c = at(e.second, {"solid", "leftStripeColor"})) it.color = long(yyjson_get_uint(c) & 0xffffff);
            s.kind = "nav";
        }
        if (!it.type.empty() && !it.id.empty() && !it.title.empty()) s.items.push_back(it);
    }
    if (s.kind.empty()) s.kind = "cards";
}
void shelves_of(yyjson_val *root, std::vector<Shelf> &out) {
    for (auto &e : all(root, {"musicCarouselShelfRenderer", "musicShelfRenderer", "gridRenderer", "shelfRenderer", "musicPlaylistShelfRenderer"})) {
        Shelf s;
        yyjson_val *head = yyjson_obj_get(e.second, "header");
        if (!head) head = yyjson_obj_get(e.second, "headerRenderer");
        size_t i, n;
        yyjson_val *k, *h;
        yyjson_obj_foreach(head, i, n, k, h) {
            s.title = text(yyjson_obj_get(h, "title"));
            if (s.title.empty()) s.title = text(yyjson_obj_get(first(h, "avatarLockupRenderer"), "title"));
            s.strap = text(yyjson_obj_get(h, "strapline"));
            if (yyjson_val *b = first(yyjson_obj_get(h, "moreContentButton"), "browseEndpoint")) { s.more_id = str(yyjson_obj_get(b, "browseId")); s.more_params = str(yyjson_obj_get(b, "params")); }
        }
        if (s.title.empty()) s.title = text(yyjson_obj_get(e.second, "title"));
        if (yyjson_val *b = at(e.second, {"bottomEndpoint", "browseEndpoint"})) { s.more_id = str(yyjson_obj_get(b, "browseId")); s.more_params = str(yyjson_obj_get(b, "params")); }
        items_of(e.second, s);
        if (!s.items.empty()) out.push_back(std::move(s));
    }
}
std::string to_json(const Item &it) {
    std::string s = "{\"t\":\"" + it.type + "\",\"id\":" + json_quote(it.id) + ",\"title\":" + json_quote(it.title);
    if (!it.params.empty()) s += ",\"p\":" + json_quote(it.params);
    if (!it.sub.empty()) s += ",\"sub\":" + json_quote(it.sub);
    if (!it.thumb.empty()) s += ",\"thumb\":" + json_quote(it.thumb);
    if (!it.len.empty()) s += ",\"len\":" + json_quote(it.len);
    if (it.color >= 0) s += ",\"color\":" + std::to_string(it.color);
    return s + "}";
}
std::string to_json(const std::vector<Shelf> &shelves) {
    std::string s = "[";
    for (auto &h : shelves) {
        if (s.size() > 1) s += ',';
        s += "{\"title\":" + json_quote(h.title) + ",\"strap\":" + json_quote(h.strap) + ",\"kind\":\"" + h.kind + "\"";
        Item more;
        browse_target(h.more_id, more);
        if (!more.type.empty()) s += ",\"more\":{\"t\":\"" + more.type + "\",\"id\":" + json_quote(more.id) + ",\"p\":" + json_quote(h.more_params) + "}";
        s += ",\"items\":[";
        for (size_t i = 0; i < h.items.size(); i++) s += (i ? "," : "") + to_json(h.items[i]);
        s += "]}";
    }
    return s + "]";
}

// ---------------------------------------------------------------- cache
std::mutex page_mutex;
struct Page { std::string json; Clock::time_point when; };
std::map<std::string, Page> pages;
unsigned pages_age = 0; // goes up when all of them became wrong: a page that was being made meanwhile is wrong too
unsigned current_age() { std::lock_guard<std::mutex> l(page_mutex); return pages_age; }
// What is known is always served at once. When it is old, one caller also has it fetched again in the background.
// build() makes the answer and calls remember() when it is worth keeping.
std::string cached(const std::string &key, const std::function<std::string()> &build) {
    std::string known;
    {
        std::lock_guard<std::mutex> l(page_mutex);
        const auto it = pages.find(key);
        const auto now = Clock::now();
        if (it != pages.end()) {
            if (now - it->second.when <= kFresh) return it->second.json;
            known = it->second.json;
            it->second.when = now;
        }
    }
    if (known.empty()) return build();
    std::thread(build).detach();
    return known;
}
void remember(const std::string &key, const std::string &json, unsigned age) { // age: when the work on it began
    std::lock_guard<std::mutex> l(page_mutex);
    if (age != pages_age) return;
    if (pages.size() > 40) { // the oldest page goes
        auto old = pages.begin();
        for (auto it = pages.begin(); it != pages.end(); ++it) if (it->second.when < old->second.when) old = it;
        pages.erase(old);
    }
    pages[key] = {json, Clock::now()};
}

// A page of the TV client with the account. It has "tiles" in shelves, or just one area without shelves.
bool tv_shelves(const std::string &id, std::vector<Shelf> &out, int more_pages) {
    std::string next;
    const size_t before = out.size();
    for (int i = 0; i <= more_pages; i++) {
        const std::string body = account_browse(next.empty() ? "browseId" : "continuation", next.empty() ? id : next);
        const Doc d(body);
        if (!d.root()) break;
        const size_t n = out.size();
        shelves_of(d.root(), out);
        if (out.size() == n) { Shelf s; items_of(d.root(), s); if (!s.items.empty()) out.push_back(std::move(s)); }
        next = continuation(d.root());
        if (next.empty()) break;
    }
    yt::log::line("tv page: %zu shelves", out.size() - before);
    return out.size() > before;
}
bool remix_shelves(const std::string &id, const std::string &params, std::vector<Shelf> &out, std::string &title, std::string &sub, std::string &thumb, std::string &error, int more_pages) {
    auto r = ask("browse", "\"browseId\":\"" + id + "\"" + (params.empty() ? "" : ",\"params\":" + json_quote(params)));
    for (int i = 0;; i++) {
        const Doc d(r.body);
        if (!r.http_ok() || !d.root()) { if (!i) error = failure(r); break; }
        if (!i) for (auto &h : all(d.root(), {"musicImmersiveHeaderRenderer", "musicVisualHeaderRenderer", "musicHeaderRenderer", "musicResponsiveHeaderRenderer"})) {
            title = text(yyjson_obj_get(h.second, "title"));
            sub = text(yyjson_obj_get(h.second, "subtitle"));
            if (sub.empty()) {
                sub = text(at(h.second, {"subscriptionButton", "subscribeButtonRenderer", "subscriberCountText"}));
                if (!sub.empty()) sub += L(" Abonnenten", " subscribers");
            }
            thumb = image(h.second, 540);
            break;
        }
        shelves_of(d.root(), out);
        const std::string next = continuation(d.root());
        if (next.empty() || i >= more_pages) break;
        r = ask("browse", "\"continuation\":" + json_quote(next));
    }
    return !out.empty();
}
Shelf history_shelf() {
    Shelf s;
    s.title = L("Nochmal anhören", "Listen again");
    s.kind = "cards";
    for (auto &t : player::history()) s.items.push_back({"song", t.id, "", t.title, t.artist, "https://i.ytimg.com/vi/" + t.id + "/mqdefault.jpg", t.length});
    return s;
}

// ---------------------------------------------------------------- track lists
struct List {
    std::mutex m;
    std::string title, sub, thumb, error, artist, artist_id; // the artist only for albums
    std::vector<Track> tracks;
    bool done = false, cut = false; // cut: longer than kListMax
    Clock::time_point when = Clock::now();
};
std::mutex lists_mutex;
std::map<std::string, std::shared_ptr<List>> lists;

void add_rows(yyjson_val *root, List &l, std::set<std::string> &seen, const std::string &artist) {
    std::lock_guard<std::mutex> g(l.m);
    for (auto &e : all(root, {"musicResponsiveListItemRenderer"})) {
        const Item it = row(e.second, true);
        if (it.type != "song" || !seen.insert(it.id).second) continue;
        if (l.tracks.size() >= kListMax) { l.cut = true; return; }
        l.tracks.push_back({it.id, it.title, it.sub.empty() ? artist : it.sub, it.len});
    }
}
bool load_remix(const std::string &id, List &l, std::string &error) {
    const bool album = id.rfind("MPRE", 0) == 0;
    auto r = ask("browse", "\"browseId\":\"" + (album ? id : "VL" + id) + "\"");
    std::set<std::string> seen, tokens;
    for (int i = 0; i < kListPages; i++) {
        const Doc d(r.body);
        if (!r.http_ok() || !d.root()) { if (i) error = L("Die Liste ist unvollständig: Die Verbindung zu YouTube ist abgebrochen", "The list is incomplete: the connection to YouTube broke off"); break; }
        std::string artist;
        if (yyjson_val *h = i ? nullptr : first(d.root(), "musicResponsiveHeaderRenderer")) {
            artist = text(yyjson_obj_get(h, "straplineTextOne"));
            std::lock_guard<std::mutex> g(l.m);
            l.title = text(yyjson_obj_get(h, "title"));
            l.sub = text(yyjson_obj_get(h, "subtitle"));
            if (!artist.empty()) l.artist = artist;
            if (yyjson_val *b = first(yyjson_obj_get(h, "straplineTextOne"), "browseEndpoint")) l.artist_id = str(yyjson_obj_get(b, "browseId"));
            l.thumb = image(h, 500);
        }
        // only the list itself, not the suggestions below it
        yyjson_val *shelf = first(d.root(), album ? "musicShelfRenderer" : "musicPlaylistShelfRenderer");
        yyjson_val *body = shelf ? shelf : i ? d.root() : nullptr;
        if (!body) break;
        add_rows(body, l, seen, artist);
        const std::string next = continuation(body);
        if (next.empty() || album || !tokens.insert(next).second) break;
        { std::lock_guard<std::mutex> g(l.m); if (l.cut) break; }
        with_retries([&] { r = ask("browse", "\"continuation\":" + json_quote(next)); return r.http_ok(); });
    }
    std::lock_guard<std::mutex> g(l.m);
    return !l.tracks.empty();
}
void load_list(std::string id, std::shared_ptr<List> l) {
    std::string name, error;
    bool ok = id != "LM" && load_remix(id, *l, error);
    if (!ok && id.rfind("MPRE", 0) != 0) // own, private lists: through the account
        ok = source_playlist(id, name, error, [&](const std::vector<Track> &t) {
            std::lock_guard<std::mutex> g(l->m);
            l->cut = t.size() > kListMax;
            l->tracks.assign(t.begin(), t.begin() + long(std::min(t.size(), kListMax)));
            return !l->cut;
        });
    std::lock_guard<std::mutex> g(l->m);
    if (l->title.empty()) l->title = id == "LM" ? std::string(L("Songs, die ich mag", "Liked Music")) : name;
    l->error = ok || !error.empty() ? error : L("Diese Liste konnte nicht geladen werden", "This list could not be loaded");
    l->done = true;
    l->when = Clock::now();
    yt::log::line("list: %zu songs%s", l->tracks.size(), !ok ? " (failed)" : l->error.empty() ? "" : " (incomplete)");
}
std::shared_ptr<List> open_list(const std::string &id, bool reload) {
    std::lock_guard<std::mutex> g(lists_mutex);
    auto &l = lists[id];
    if (l) {
        std::lock_guard<std::mutex> h(l->m);
        // a failed one is served for a moment too, or nobody would ever see why it failed
        if (!l->done || (!reload && Clock::now() - l->when < (l->error.empty() ? Clock::duration(kFresh) : kFailed))) return l;
    }
    l = std::make_shared<List>();
    auto result = l;
    std::thread(load_list, id, l).detach();
    while (lists.size() > 12) { // the oldest finished list goes
        auto old = lists.end();
        for (auto it = lists.begin(); it != lists.end(); ++it) if (it->first != id && (old == lists.end() || it->second->when < old->second->when)) old = it;
        if (old == lists.end()) break;
        lists.erase(old);
    }
    return result;
}
std::shared_ptr<List> known_list(const std::string &id) {
    std::lock_guard<std::mutex> g(lists_mutex);
    const auto it = lists.find(id);
    return it == lists.end() ? nullptr : it->second;
}
} // namespace

static std::string build_page(const std::string &key, const std::string &id, const std::string &params) {
    const unsigned age = current_age();
    std::string title, sub, thumb, error;
    const bool signed_in = !account_token().empty();
    bool local = false; // no personal shelves: the page starts with what this console played, see catalog_page
    std::vector<Shelf> shelves;
    if (id == "home") {
        // with an account the TV client's personal page, otherwise this console's history; the general shelves below
        if (!signed_in || !tv_shelves("FEtopics_music", shelves, 2)) local = true;
        for (auto &h : shelves) if (h.title.empty()) h.title = L("Für dich", "For you");
        if (shelves.size() < 10) remix_shelves("FEmusic_home", "", shelves, title, sub, thumb, error, 3);
        title.clear(); sub.clear(); thumb.clear();
    } else if (id.rfind("library", 0) == 0) {
        if (!signed_in) return "{\"signin\":true,\"shelves\":[]}";
        const bool artists = id == "library:artists", playlists = id == "library:playlists";
        Shelf s;
        s.kind = "cards";
        if (id == "library" || playlists) s.items.push_back({"playlist", "LM", "", L("Songs, die ich mag", "Liked Music"), L("Automatische Playlist", "Auto playlist"), "", ""});
        if (playlists) for (auto &p : account_playlists(error)) if (p.id != "LM") s.items.push_back({"playlist", p.id, "", p.title, p.subtitle, p.thumb, ""});
        if (!playlists) { // recently played: playlists, artists and albums mixed
            std::vector<Shelf> parts;
            std::set<std::string> seen{"LM"};
            tv_shelves(id == "library:albums" ? "FEmusic_liked_albums" : "FEmusic_library_landing", parts, 6);
            for (auto &h : parts) for (auto &it : h.items) if (it.type != "song" && (!artists || it.type == "artist") && seen.insert(it.id).second) s.items.push_back(it);
        }
        if (!s.items.empty()) shelves.push_back(std::move(s));
    } else if (id.rfind("FEmusic", 0) == 0 || id.rfind("UC", 0) == 0) {
        for (char c : id) if (!isalnum((unsigned char)c) && c != '_' && c != '-') return "{\"error\":\"id\",\"shelves\":[]}";
        remix_shelves(id, params, shelves, title, sub, thumb, error, 1);
    } else return "{\"error\":\"id\",\"shelves\":[]}";
    if (shelves.empty() && error.empty()) error = L("Hier gibt es gerade nichts", "Nothing here right now");
    if (!shelves.empty()) error.clear();
    const std::string json = std::string("{\"local\":") + (local ? "true" : "false") + ",\"title\":" + json_quote(title) + ",\"sub\":" + json_quote(sub) + ",\"thumb\":" + json_quote(thumb) + ",\"error\":" + json_quote(error) + ",\"shelves\":" + to_json(shelves) + "}";
    if (!shelves.empty()) {
        if (!local || !account_signed_in()) remember(key, json, age); // without the personal part only until the account answers again
        std::vector<std::string> small, large; // what the first screen shows
        for (auto &h : shelves) for (size_t i = 0; i < h.items.size() && i < (shelves.size() == 1 ? 40u : 7u); i++) (h.kind == "songs" ? small : large).push_back(h.items[i].thumb);
        covers_prefetch(large, 226);
        covers_prefetch(small, 60);
    }
    return json;
}
std::string catalog_page(const std::string &id, const std::string &params) {
    const std::string key = id + "|" + params;
    std::string json = cached(key, [=] { return build_page(key, id, params); });
    if (json.rfind("{\"local\":true", 0) == 0) { // the history changes with every song, so it is never cached
        const Shelf again = history_shelf();
        const std::string start = "\"shelves\":[";
        const size_t at = json.rfind(start, json.find("\"items\"")); // the list itself, not a title that looks like it
        if (!again.items.empty() && at != std::string::npos) {
            const std::string one = to_json(std::vector<Shelf>{again});
            const bool empty = json.compare(at + start.size(), 1, "]") == 0;
            json.insert(at + start.size(), one.substr(1, one.size() - 2) + (empty ? "" : ","));
        }
    }
    return json;
}
static std::string build_search(const std::string &key, const std::string &query, const std::string &filter) {
    const unsigned age = current_age();
    const char *kind = filter == "albums" ? "IY" : filter == "artists" ? "Ig" : filter == "playlists" ? "Io" : "II";
    const auto r = ask("search", "\"query\":" + json_quote(query) + ",\"params\":\"EgWKAQ" + kind + "AWoMEA4QChADEAQQCRAF\"");
    std::string error;
    std::vector<Shelf> shelves;
    {
        const Doc d(r.body);
        if (r.http_ok() && d.root()) shelves_of(d.root(), shelves);
        else error = failure(r);
    }
    Shelf s;
    s.kind = filter.empty() ? "songs" : "cards";
    for (auto &h : shelves) for (auto &it : h.items) s.items.push_back(it);
    if (s.items.empty() && filter.empty()) for (auto &f : source_search(query, error)) s.items.push_back({"song", f.id, "", f.title, f.artist, f.thumb, ""});
    if (s.items.empty()) return "{\"error\":" + json_quote(error.empty() ? L("Keine Treffer", "No results") : error) + ",\"shelves\":[]}";
    const std::string json = "{\"error\":\"\",\"shelves\":" + to_json(std::vector<Shelf>{s}) + "}";
    remember(key, json, age);
    return json;
}
std::string catalog_search(const std::string &query, const std::string &filter, bool &found) {
    const std::string key = "search|" + filter + "|" + query, json = cached(key, [=] { return build_search(key, query, filter); });
    found = json.rfind("{\"error\":\"\"", 0) == 0;
    return json;
}
static std::string build_artists(const std::string &key, const std::string &video) {
    const unsigned age = current_age();
    const auto r = ask("next", "\"videoId\":" + json_quote(video) + ",\"isAudioOnly\":true");
    const Doc d(r.body);
    std::set<std::string> seen;
    std::string json;
    const auto add = [&](const std::string &id, const std::string &name) {
        if (id.rfind("UC", 0) == 0 && seen.insert(id).second) json += (json.empty() ? "[" : ",[") + json_quote(name) + "," + json_quote(id) + "]";
    };
    if (r.http_ok()) for (auto &e : all(d.root(), {"playlistPanelVideoRenderer"})) {
        if (str(yyjson_obj_get(e.second, "videoId")) != video) continue;
        size_t i, n;
        yyjson_val *run;
        yyjson_arr_foreach(at(e.second, {"longBylineText", "runs"}), i, n, run) // artists, then album and year
            add(str(at(run, {"navigationEndpoint", "browseEndpoint", "browseId"})), str(yyjson_obj_get(run, "text")));
        if (seen.empty()) for (auto &b : all(yyjson_obj_get(e.second, "menu"), {"browseEndpoint"})) // only named in the menu: "Go to artist"
            add(str(yyjson_obj_get(b.second, "browseId")), text(yyjson_obj_get(e.second, "shortBylineText")));
        break;
    }
    json = "[" + json + "]";
    if (!seen.empty()) remember(key, json, age);
    return json;
}
std::string catalog_artists(const std::string &video) {
    const std::string key = "artists|" + video;
    return cached(key, [=] { return build_artists(key, video); });
}
std::vector<Track> catalog_radio(const std::string &id) {
    std::vector<Track> out;
    const auto r = ask("next", "\"videoId\":" + json_quote(id) + ",\"playlistId\":" + json_quote("RDAMVM" + id) + ",\"params\":\"wAEB\",\"isAudioOnly\":true");
    const Doc d(r.body);
    std::set<std::string> seen{id};
    if (r.http_ok() && d.root()) for (auto &e : all(d.root(), {"playlistPanelVideoRenderer"})) {
        const std::string v = str(yyjson_obj_get(e.second, "videoId")), title = text(yyjson_obj_get(e.second, "title"));
        if (v.size() != 11 || title.empty() || !music_video(yyjson_obj_get(e.second, "navigationEndpoint"), true) || !seen.insert(v).second) continue;
        std::string by = text(yyjson_obj_get(e.second, "longBylineText")); // "artist . album . year"
        by = by.substr(0, by.find(" \xe2\x80\xa2 "));
        out.push_back({v, title, by, text(yyjson_obj_get(e.second, "lengthText"))});
    }
    yt::log::line("radio: http %ld, %zu songs", long(r.status), out.size());
    return out;
}
std::string list_json(const std::string &id, size_t from, bool reload) {
    auto l = from && !reload ? known_list(id) : nullptr; // whoever is reading it gets the rest of the same list
    if (!l) l = open_list(id, reload);
    std::lock_guard<std::mutex> g(l->m);
    std::string s = "{\"id\":" + json_quote(id) + ",\"title\":" + json_quote(l->title) + ",\"sub\":" + json_quote(l->sub) + ",\"thumb\":" + json_quote(l->thumb) +
        ",\"artist\":" + json_quote(l->artist) + ",\"artist_id\":" + json_quote(l->artist_id.rfind("UC", 0) == 0 ? l->artist_id : "") +
        ",\"error\":" + json_quote(l->error) + ",\"note\":" + json_quote(l->cut ? L("Nur die ersten 2000 Songs werden geladen", "Only the first 2000 songs are loaded") : "") + ",\"done\":" + (l->done ? "true" : "false") + ",\"from\":" + std::to_string(from) + ",\"tracks\":[";
    for (size_t i = from; i < l->tracks.size(); i++) s += (i > from ? "," : "") + track_json(l->tracks[i]);
    return s + "]}";
}
bool list_state(const std::string &id, ListState &out) {
    const auto l = known_list(id);
    if (!l) return false;
    std::lock_guard<std::mutex> g(l->m);
    out = {l->title, l->tracks, l->done, !l->error.empty()};
    return true;
}
void list_open(const std::string &id, bool reload) { open_list(id, reload); }
void catalog_forget_list(const std::string &id) {
    std::lock_guard<std::mutex> g(lists_mutex);
    lists.erase(id);
}
void catalog_forget_all() {
    { std::lock_guard<std::mutex> l(page_mutex); pages_age++; pages.clear(); }
    std::lock_guard<std::mutex> g(lists_mutex);
    lists.clear();
}
void catalog_forget_account() {
    std::lock_guard<std::mutex> l(page_mutex);
    pages_age++;
    for (auto it = pages.begin(); it != pages.end();) it = it->first.rfind("home|", 0) == 0 || it->first.rfind("library", 0) == 0 ? pages.erase(it) : std::next(it);
    std::lock_guard<std::mutex> g(lists_mutex);
    lists.clear();
}

