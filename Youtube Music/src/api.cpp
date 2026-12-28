// SPDX-License-Identifier: GPL-3.0-or-later
#include "api.h"
#include "access.h"
#include "account.h"
#include "audio_out.h"
#include "catalog.h"
#include "console.h"
#include "covers.h"
#include "files.h"
#include "homeapp.h"
#include "json.h"
#include "lang.h"
#include "netcheck.h"
#include "player.h"
#include "yt/log.hpp"
#include "web_ui.gen.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>

namespace {
std::string data_folder, language_file, no_tile_file; // no_tile_file: exists once the question about the tile was declined
std::atomic<bool> removed{false}; // everything is deleted, the program is about to end
std::atomic<int> card_state{0}, card_opened{0}, icon_loaded{0}, console_clicks{0}; // card_state: 0 not yet, 1 sent, -1 not available
std::mutex info_mutex; // protects the rest
std::string audio_info, net_problem, page_error;
bool audio_ok = false;

web::Reply json_reply(const std::string &body) { return {200, body, "application/json; charset=utf-8"}; }
web::Reply html_reply(const std::string &body) { return {200, body, "text/html; charset=utf-8"}; }
const char *yes_no(bool b) { return b ? "true" : "false"; }

std::string field(yyjson_val *o, const char *name, size_t most) { return utf8(json::str(yyjson_obj_get(o, name)), most); }
std::string id_field(yyjson_val *o, const char *name) { return source_id(field(o, name, 161)); }
bool is_song(const std::string &id) { return id.size() == 11; }
Track track_field(yyjson_val *o, const char *id) { return {id_field(o, id), field(o, "title", 200), field(o, "artist", 200), field(o, "length", 12)}; }

// Error texts of the page can hold its address: that stays out of the log
std::string without_addresses(std::string s) {
    for (size_t p = 0; (p = s.find("http", p)) != std::string::npos; p += 6) {
        const size_t e = s.find_first_of(" )\n", p);
        s.replace(p, (e == std::string::npos ? s.size() : e) - p, "(page)");
    }
    return s;
}
// After a search without an answer: does the DNS block YouTube? Common with the DNS servers used for jailbreaks.
void probe_network() {
    static std::atomic<bool> busy{false};
    if (busy.exchange(true)) return;
    std::thread([] {
        const NetCheck n = net_check();
        std::string text;
        if (n.kind == NetCheck::offline) text = L("Kein Internet: die Konsole erreicht keinen Namen im Netz.", "No Internet: the console cannot resolve any name.");
        else if (n.kind == NetCheck::dns_blocked) {
            text = L("Der DNS der Konsole blockiert YouTube: ", "The console's DNS is blocking YouTube: ");
            for (size_t i = 0; i < n.blocked.size(); i++) text += (i ? ", " : "") + n.blocked[i];
        }
        { std::lock_guard<std::mutex> l(info_mutex); net_problem = text; }
        if (!text.empty()) yt::log::line("net: %s", text.c_str());
        busy = false;
    }).detach();
}
// What to play was chosen last. A list that is still loading must not replace a song chosen after it
std::mutex choice_mutex;
unsigned choice = 0;
unsigned new_choice() { std::lock_guard<std::mutex> l(choice_mutex); return ++choice; }
bool still_chosen(unsigned mine) { std::lock_guard<std::mutex> l(choice_mutex); return choice == mine; }

// Puts a list into the queue, from index on. If it is still loading, the rest follows.
// clicked: the song the page showed at index. The list may have changed since, so this song counts, not the number.
bool play_list(const std::string &id, size_t index, bool shuffled, const Track &clicked) {
    const auto wait = [](int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); };
    if (id.empty()) return false;
    const unsigned mine = new_choice();
    ListState list;
    const bool known = list_state(id, list);
    const ListState before = list;
    const auto shown = [&](const Track &t) { return t.id == clicked.id; };
    // The list the page shows is played as it is. Started from its cover it is loaded again when it is old or incomplete
    if (!known || list.failed || clicked.id.empty() || std::none_of(list.tracks.begin(), list.tracks.end(), shown)) list_open(id, list.failed);
    for (int i = 0; i < 80; i++) { // wait for the first songs
        if (!still_chosen(mine)) return true;
        if (!list_state(id, list)) list_open(id, false);
        else if (list.done || (list.tracks.size() > index && (clicked.id.empty() || list.tracks[index].id == clicked.id))) break;
        wait(150);
    }
    if (list.tracks.empty()) list = before; // could not be loaded now: better the old one
    if (list.tracks.empty()) return false;
    if (!clicked.id.empty() && (index >= list.tracks.size() || list.tracks[index].id != clicked.id)) {
        const auto it = std::find_if(list.tracks.begin(), list.tracks.end(), shown);
        index = std::min(index, list.tracks.size());
        if (it != list.tracks.end()) index = size_t(it - list.tracks.begin());
        else list.tracks.insert(list.tracks.begin() + long(index), clicked); // no longer in the list
    }
    unsigned token;
    {
        std::lock_guard<std::mutex> l(choice_mutex);
        if (choice != mine) return true;
        token = player::play(list.tracks, list.title, index, shuffled);
    }
    if (!list.done || list.failed) std::thread([id, token, wait] {
        for (int again = 0; again < 5; again++) { // when it broke off, a few more tries
            ListState all;
            for (int i = 0; i < 1200 && list_state(id, all) && !all.done; i++) wait(500);
            if (!player::extend(token, all.tracks) || !all.failed) return;
            wait(15000);
            list_open(id, true);
        }
    }).detach();
    return true;
}

std::string status(bool console) { // what the page asks for every second
    std::lock_guard<std::mutex> l(info_mutex);
    std::string s = std::string(",\"version\":") + json_quote(kVersion) + ",\"lang\":\"" + ui_code() + "\",\"lang_set\":\"" + ui_choice() + "\",\"audio_ok\":" + yes_no(audio_ok) + ",\"audio\":" + json_quote(audio_info) +
        ",\"card\":[" + std::to_string(card_state) + "," + std::to_string(icon_loaded) + "," + std::to_string(card_opened) + "," + std::to_string(console_clicks) + "],\"tile\":" + json_quote(home_app_state()) +
        ",\"tile_ask\":" + yes_no(!home_app_installed() && load_file(no_tile_file, 8).empty()) + ",\"tile_all\":" + yes_no(home_app_takes_all()) +
        ",\"js\":" + json_quote(page_error) + ",\"net\":" + json_quote(net_problem) + ",\"account\":" + account_json();
    if (console) s += std::string(",\"console\":true,\"ask\":") + yes_no(access_needed()) + ",\"pair\":" + json_quote(access_code());
    return player::status(s);
}
web::Reply search(const std::string &words, const std::string &filter) {
    if (words.empty()) return json_reply("{\"error\":\"\",\"shelves\":[]}");
    bool found = false;
    const std::string answer = catalog_search(words, filter, found);
    if (!found) probe_network();
    else { std::lock_guard<std::mutex> l(info_mutex); net_problem.clear(); }
    return json_reply(answer);
}
web::Reply picture(const std::string &url, int size) {
    const auto data = cover_get(url, size);
    if (!data) return {404, "no picture"};
    const char *type = data->compare(0, 4, "\x89PNG") == 0 ? "image/png" : data->compare(0, 4, "RIFF") == 0 ? "image/webp" : "image/jpeg";
    return {200, *data, type, "public, max-age=604800, immutable"};
}

const web::Reply kNotPaired{401, "this device has to enter the code first"};

web::Reply get(const web::Request &q, bool allowed) {
    const std::string &p = q.path;
    // For everybody: without them a new device could not even ask for the code
    if (p == "/") {
        if (q.query == "card=1") { card_opened++; yt::log::line("control center card opened"); }
        return html_reply(std::string((const char *)WEB_UI, sizeof WEB_UI));
    }
    if (p == "/app") return html_reply(app_page(web::lan_ip(), kHttpPort, q.console && access_needed() ? access_code() : ""));
    if (p == "/icon.png") { icon_loaded++; return {200, app_icon_png(), "image/png"}; }
    if (!allowed) return kNotPaired;

    if (p == "/api/status") return json_reply(status(q.console));
    if (p == "/api/queue") return json_reply(player::queue_page());
    if (p == "/api/page") return json_reply(catalog_page(q.arg("id", 160), q.arg("p", 600)));
    if (p == "/api/search") return search(q.arg("q", 200), q.arg("f", 12));
    if (p == "/img") return picture(q.arg("u", 700), atoi(q.arg("s", 4).c_str()));
    if (p == "/api/artists") {
        const std::string id = source_id(q.arg("id", 32));
        return json_reply(is_song(id) ? catalog_artists(id) : "[]");
    }
    if (p == "/api/list") {
        const std::string id = source_id(q.arg("id", 160));
        if (id.empty()) return {400, "id"};
        return json_reply(list_json(id, size_t(strtoul(q.arg("from", 8).c_str(), nullptr, 10)), q.arg("reload", 1) == "1"));
    }
    return {404, "not found"};
}

web::Reply pair(yyjson_val *r, unsigned from) {
    std::string key;
    const int wait = access_pair(field(r, "code", 12), from, key);
    if (wait) return json_reply("{\"ok\":false,\"wait\":" + std::to_string(std::max(0, wait)) + "}");
    web::Reply reply = json_reply("{\"ok\":true}");
    reply.cookie = "ytmusic=" + key;
    return reply;
}
web::Reply add_to_playlist(yyjson_val *r) {
    const std::string list = id_field(r, "list"), id = id_field(r, "id");
    std::string error;
    const bool added = !list.empty() && is_song(id) && account_add_to_playlist(list, id, error);
    if (added) catalog_forget_list(list);
    return json_reply(std::string("{\"ok\":") + yes_no(added) + ",\"error\":" + json_quote(error) + "}");
}
bool change_access(yyjson_val *r) {
    yyjson_val *ask = yyjson_obj_get(r, "ask");
    if (yyjson_is_bool(ask)) return access_need(yyjson_get_bool(ask));
    return yyjson_get_bool(yyjson_obj_get(r, "forget")) && access_forget_devices();
}
bool change_tile(yyjson_val *r) { // {"add": true} from the question or the settings, {"add": false} = do not ask again
    yyjson_val *add = yyjson_obj_get(r, "add");
    if (!yyjson_is_bool(add)) return false;
    return yyjson_get_bool(add) ? home_app_install(kHttpPort) : store_file(no_tile_file, "no");
}
// Deletes what YT Music has stored on this console, takes the tile away and ends the program
web::Reply remove_all() {
    static std::mutex once;
    std::lock_guard<std::mutex> l(once);
    if (removed) return {400, L("Ungültige Anfrage", "Invalid request")};
    const bool tile = home_app_remove();
    const std::string why = tile ? "" : home_app_state();
    account_logout();
    player::action("clear", 0);
    audio_shutdown();
    yt::log::close();
    bool data = false;
    for (int i = 0; i < 5 && !data; i++) { // something may just be saving
        if (i) std::this_thread::sleep_for(std::chrono::milliseconds(300));
        data = remove_folder(data_folder);
    }
    removed = true;
    console_notify(!data ? L("YT Music wurde beendet, aber nicht alle Daten ließen sich löschen: ", "YT Music has ended, but some data could not be deleted: ") + data_folder
                   : tile ? std::string(L("YT Music wurde beendet und alle Daten sind gelöscht.", "YT Music has ended and all its data is deleted."))
                          : std::string(L("YT Music wurde beendet und alle Daten sind gelöscht. Nur die Kachel ist noch da.", "YT Music has ended and all its data is deleted. Only the tile is still there.")));
    std::thread([] { std::this_thread::sleep_for(std::chrono::seconds(2)); _exit(0); }).detach(); // after the answer is sent
    return json_reply(std::string("{\"ok\":true,\"data\":") + yes_no(data) + ",\"tile\":" + yes_no(tile) + ",\"why\":" + json_quote(why) + "}");
}
bool choose_language(const std::string &code) {
    if (!ui_choose(code.c_str())) return false;
    store_file(language_file, code);
    catalog_forget_all();
    return true;
}
bool play_song(const Track &t, const std::string &where) {
    if (!is_song(t.id)) return false;
    if (where == "next" || where == "end") return player::add(t, where == "next" ? player::Where::next : player::Where::end);
    new_choice();
    return player::add(t, player::Where::now);
}
web::Reply post(const web::Request &q, bool allowed) {
    const std::string &p = q.path;
    const json::Doc d(q.body);
    yyjson_val *r = d.root();
    if (!r) return {400, "invalid JSON"};
    if (p == "/api/pair") return pair(r, q.from);
    if (!allowed) return kNotPaired;
    if (p == "/api/addto") return add_to_playlist(r);
    if (p == "/api/remove" && q.console && yyjson_get_bool(yyjson_obj_get(r, "sure"))) return remove_all(); // not from a phone

    const auto number = [r](const char *name) { return int(yyjson_get_int(yyjson_obj_get(r, name))); };
    bool ok = false;
    if (p == "/api/action") {
        const std::string what = field(r, "action", 16);
        if (what == "play" || what == "clear") new_choice();
        ok = player::action(what, number("value"), id_field(r, "id"));
    }
    else if (p == "/api/play") ok = play_song(track_field(r, "id"), field(r, "where", 8));
    else if (p == "/api/playlist") ok = play_list(id_field(r, "id"), size_t(std::max(0, number("index"))), yyjson_get_bool(yyjson_obj_get(r, "shuffle")), track_field(r, "song"));
    else if (p == "/api/access") ok = q.console && change_access(r); // a paired phone could otherwise let everyone in
    else if (p == "/api/language") ok = choose_language(field(r, "lang", 4));
    else if (p == "/api/tile") ok = change_tile(r);
    else if (p == "/api/card") ok = api_card(L("Musik auswählen und steuern", "Choose and control your music"));
    else if (p == "/api/login") { account_login(); ok = true; }
    else if (p == "/api/logout") { account_logout(); catalog_forget_account(); ok = true; }
    else if (p == "/api/oops") { // an error in the page's own script
        std::lock_guard<std::mutex> l(info_mutex);
        page_error = without_addresses(field(r, "text", 400));
        yt::log::line("page error: %s", page_error.c_str());
        ok = true;
    }
    if (ok) return json_reply("{\"ok\":true}");
    return {400, L("Ungültige Anfrage", "Invalid request")};
}
} // namespace

void api_start(const std::string &data_dir) {
    data_folder = data_dir;
    language_file = data_dir + "/language.txt";
    no_tile_file = data_dir + "/no-tile";
    ui_choose(load_file(language_file, 8).substr(0, 2).c_str());
}
void api_audio(bool ok, const std::string &info) {
    std::lock_guard<std::mutex> l(info_mutex);
    audio_ok = ok;
    audio_info = info;
}
bool api_card(const std::string &text) {
    const bool ok = card_notice(text, kHttpPort);
    card_state = ok ? 1 : -1;
    return ok;
}
web::Reply api_answer(const web::Request &q) {
    if (removed) return {503, "YT Music has ended"};
    if (q.post && q.console) console_clicks++;
    const bool allowed = q.console || access_allowed(q.cookies);
    return q.post ? post(q, allowed) : get(q, allowed);
}
