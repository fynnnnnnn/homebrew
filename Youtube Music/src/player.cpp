// SPDX-License-Identifier: GPL-3.0-or-later
// Structure after miami-ytradio (loading, fetching ahead, endless radio), rewritten without the game part.
#include "player.h"
#include "audio_out.h"
#include "decode.h"
#include "lang.h"
#include "catalog.h"
#include "net_compat.h"
#include "yt/log.hpp"
#include "third_party/yyjson/yyjson.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <future>
#include <memory>
#include <mutex>
#include <random>
#include <set>
#include <thread>

namespace {
constexpr unsigned kRate = 48000;
constexpr size_t kQueueMax = 2000, kHistoryMax = 30;
enum Repeat { off = 0, all = 1, one = 2 };

std::mutex m; // protects everything down to the blank line
std::vector<Track> queue;
std::vector<size_t> order; // play order when shuffled, positions in queue
size_t current = 0;
long queue_rev = 1;
bool paused = true, shuffle = false, endless = true, notify_songs = true;
unsigned list_token = 0; // which list is in the queue right now
std::vector<Track> recent; // recently played, newest first
int repeat = off, volume = 100, failures = 0;
std::string list_name, error, dir;
Said state;
bool starting = false; // a song was chosen and its sound is not there yet
double length_s = 0;
bool radio_busy = false; // similar songs are being fetched
std::string radio_none; // the song (and queue) for which YouTube knew nothing new
std::string seek_id; // the song that should start at a certain position
unsigned long long seek_frames = 0;
std::mt19937 rng{std::random_device{}()};

std::atomic<unsigned> generation{1}; // goes up when the running song has to stop
std::atomic<unsigned long long> played{0}; // frames of the current song
std::atomic<bool> flush_wanted{false};
std::mutex file_mutex;

void wait_ms(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
void interrupt() { flush_wanted = true; generation++; }

void reshuffle() { // the current song first, the rest mixed
    order.clear();
    for (size_t i = 0; i < queue.size(); i++) if (i != current) order.push_back(i);
    std::shuffle(order.begin(), order.end(), rng);
    if (current < queue.size()) order.insert(order.begin(), current);
}
size_t order_pos() {
    if (order.size() != queue.size()) reshuffle();
    const auto it = std::find(order.begin(), order.end(), current);
    return it == order.end() ? 0 : size_t(it - order.begin());
}
// Neighbour of the current song; false = end of the list (and no repeat)
bool neighbour(int dir_, bool wrap, size_t &out) {
    const size_t n = queue.size();
    if (!n) return false;
    const size_t at = shuffle ? order_pos() : current;
    if (dir_ > 0 && at + 1 >= n) { if (!wrap) return false; out = shuffle ? order[0] : 0; return true; }
    if (dir_ < 0 && at == 0) { if (!wrap) return false; out = shuffle ? order[n - 1] : n - 1; return true; }
    const size_t to = dir_ > 0 ? at + 1 : at - 1;
    out = shuffle ? order[to] : to;
    return true;
}
void insert_track(size_t at, const Track &t) { // at is always behind the current song
    if (shuffle) order_pos();
    queue.insert(queue.begin() + long(at), t);
    if (shuffle) {
        for (size_t &k : order) if (k >= at) k++;
    }
}

bool write_file(const std::string &name, const std::string &body) {
    const std::string to = dir + "/" + name, tmp = to + ".tmp";
    FILE *f = fopen(tmp.c_str(), "wb");
    if (!f) return false;
    bool ok = fwrite(body.data(), 1, body.size(), f) == body.size();
    if (fflush(f)) ok = false;
    if (fclose(f)) ok = false;
    return ok && replace_file(tmp, to);
}
std::string read_file(const std::string &name) {
    std::string s;
    FILE *f = fopen((dir + "/" + name).c_str(), "rb");
    if (!f) return s;
    char b[4096];
    for (size_t n; (n = fread(b, 1, sizeof b, f)) > 0 && s.size() < 4u << 20;) s.append(b, n);
    fclose(f);
    return s;
}
std::string track_json(const Track &t) { return "[" + json_quote(t.id) + "," + json_quote(t.title) + "," + json_quote(t.artist) + "," + json_quote(t.length) + "]"; }
std::string queue_json() {
    std::string s = "[";
    for (size_t i = 0; i < queue.size(); i++) {
        if (i) s += ',';
        s += track_json(queue[i]);
    }
    return s + "]";
}
// Copies under the lock and writes outside of it: the web page never waits for the disk.
void save(bool with_queue) {
    std::string settings, list, seen;
    {
        std::lock_guard<std::mutex> l(m);
        settings = "{\"index\":" + std::to_string(current) + ",\"pos\":" + std::to_string(played.load() / kRate) + ",\"volume\":" + std::to_string(volume) +
                   ",\"shuffle\":" + (shuffle ? "true" : "false") + ",\"repeat\":" + std::to_string(repeat) + ",\"endless\":" + (endless ? "true" : "false") +
                   ",\"notify\":" + (notify_songs ? "true" : "false") + ",\"name\":" + json_quote(list_name) + "}";
        if (with_queue) list = queue_json();
        for (auto &t : recent) seen += (seen.empty() ? "" : ",") + track_json(t);
    }
    std::lock_guard<std::mutex> l(file_mutex);
    if (with_queue) write_file("queue.json", list);
    write_file("settings.json", settings);
    write_file("history.json", "[" + seen + "]");
}
std::string str(yyjson_val *o, const char *k) { const char *s = yyjson_get_str(yyjson_obj_get(o, k)); return s ? s : ""; }
void read_tracks(const char *file, std::vector<Track> &out, size_t most) {
    const std::string s = read_file(file);
    yyjson_doc *d = yyjson_read(s.data(), s.size(), 0);
    if (!d) return;
    size_t i, n;
    yyjson_val *v;
    yyjson_arr_foreach(yyjson_doc_get_root(d), i, n, v) {
        const bool old = yyjson_is_obj(v); // format of 1.0
        const auto part = [&](size_t k, const char *name) { const char *x = yyjson_get_str(old ? yyjson_obj_get(v, name) : yyjson_arr_get(v, k)); return std::string(x ? x : ""); };
        const Track t{part(0, "id"), part(1, "title"), part(2, "artist"), part(3, "length")};
        if (t.id.size() == 11 && out.size() < most) out.push_back(t);
    }
    yyjson_doc_free(d);
}
void restore() {
    std::lock_guard<std::mutex> l(m);
    const std::string s = read_file("settings.json");
    read_tracks("queue.json", queue, kQueueMax);
    read_tracks("history.json", recent, kHistoryMax);
    if (yyjson_doc *d = yyjson_read(s.data(), s.size(), 0)) {
        yyjson_val *r = yyjson_doc_get_root(d), *v;
        if (yyjson_is_int(v = yyjson_obj_get(r, "volume"))) volume = std::clamp(int(yyjson_get_int(v)), 0, 100);
        if (yyjson_is_int(v = yyjson_obj_get(r, "repeat"))) repeat = std::clamp(int(yyjson_get_int(v)), 0, 2);
        if (yyjson_is_bool(v = yyjson_obj_get(r, "shuffle"))) shuffle = yyjson_get_bool(v);
        if (yyjson_is_bool(v = yyjson_obj_get(r, "endless"))) endless = yyjson_get_bool(v);
        if (yyjson_is_bool(v = yyjson_obj_get(r, "notify"))) notify_songs = yyjson_get_bool(v);
        list_name = str(r, "name");
        const long long at = yyjson_get_sint(yyjson_obj_get(r, "index")), pos = yyjson_get_sint(yyjson_obj_get(r, "pos"));
        if (at >= 0 && size_t(at) < queue.size()) {
            current = size_t(at);
            if (pos > 0) { seek_id = queue[current].id; seek_frames = (unsigned long long)pos * kRate; played = seek_frames; }
        }
        yyjson_doc_free(d);
    }
    state = queue.empty() ? Said{"Bereit", "Ready"} : Said{"Pausiert", "Paused"};
}

bool decode_song(Song &song, const PcmSink &sink, std::string &why, double start_s, double *at, const std::function<bool()> &stop) {
    if (song.remote) {
        auto r = song.remote;
        return decode_audio(remote_size(*r), [r, &stop](int64_t p, uint8_t *o, int n) { return remote_read(*r, p, o, n, stop); }, sink, why, start_s, at);
    }
    return decode_audio(song.bytes, sink, why, start_s, at);
}

// Fetches a song in the background: the next one ahead of time, or the current one while the player stays free to react
struct Ahead {
    std::future<Song> song;
    std::string id;
    std::shared_ptr<std::atomic<unsigned>> cancel;
    void fetch(const Track &t) {
        if (song.valid() && id == t.id) return;
        drop();
        id = t.id;
        cancel = std::make_shared<std::atomic<unsigned>>(0);
        song = std::async(std::launch::async, [t, c = cancel] { return source_song(t, *c, 0); });
    }
    bool has(const Track &t) const { return song.valid() && id == t.id; }
    // false = the player has to do something else. The fetch goes on: after seeking, the same song is wanted again.
    bool load(const Track &t, unsigned epoch, Song &out) {
        for (bool early = has(t);; early = false) {
            fetch(t);
            while (song.wait_for(std::chrono::milliseconds(20)) != std::future_status::ready) if (generation.load() != epoch) return false;
            out = song.get();
            if (out.ready() || !early) return true; // fetched ahead and failed: that was a while ago, so ask again
        }
    }
    void drop() { // don't wait for it: the request can take seconds
        if (!song.valid()) return;
        cancel->store(1);
        std::thread([f = std::move(song)]() mutable { (void)f.get(); }).detach();
    }
};

bool plays_last() { size_t to; return endless && repeat == off && current < queue.size() && !neighbour(+1, false, to); } // under m
std::string radio_key(const Track &t) { return t.id + " " + std::to_string(queue_rev); }
void add_related(const Track &track) { // endless radio: the last song is playing, add similar ones
    std::vector<Track> more = catalog_radio(track.id);
    if (more.empty()) more = source_related(track.id, false);
    size_t added = 0;
    {
        std::lock_guard<std::mutex> l(m);
        radio_busy = false;
        if (!plays_last() || queue[current].id != track.id) return; // seeking is fine, another song is not
        std::set<std::string> have;
        for (auto &t : queue) have.insert(t.id);
        for (auto &t : more) if (queue.size() < kQueueMax && have.insert(t.id).second) { queue.push_back(t); if (shuffle) order.push_back(queue.size() - 1); added++; }
        if (added) queue_rev++;
        else if (!more.empty()) radio_none = radio_key(track); // without an answer it is tried again
    }
    yt::log::line("endless: %zu songs added", added);
    if (added) save(true);
}

void run() {
    Ahead ahead;
    Song kept; // played last: seeking and repeating without another download
    auto idle_since = std::chrono::steady_clock::now();
    bool is_idle = false;
    int tries = 0; // of the same song, while there is no connection
    std::chrono::steady_clock::time_point tries_since;
    // At the start of a song and every ten seconds, because the queue can change: have the next song ready, or find more
    const auto look_ahead = [&] {
        Track next, last;
        {
            std::lock_guard<std::mutex> l(m);
            size_t to = 0;
            if (current >= queue.size()) return;
            if (neighbour(+1, repeat == all, to)) { if (to != current) next = queue[to]; }
            else if (plays_last() && !radio_busy && radio_none != radio_key(queue[current])) { last = queue[current]; radio_busy = true; }
        }
        if (!next.id.empty()) ahead.fetch(next);
        if (!last.id.empty()) std::thread(add_related, last).detach();
    };
    for (;;) {
        if (flush_wanted.exchange(false)) audio_flush();
        const unsigned epoch = generation.load();
        Track track;
        {
            std::lock_guard<std::mutex> l(m);
            if (!paused && current < queue.size()) {
                track = queue[current];
                if (seek_id != track.id) { played = 0; length_s = 0; } // don't show the old song's time
                state = Said{"Wird geladen", "Loading"}; starting = true; }
        }
        if (track.id.empty()) {
            tries = 0;
            if (!is_idle && std::chrono::steady_clock::now() - idle_since > std::chrono::seconds(20)) { audio_idle(); is_idle = true; }
            wait_ms(50);
            continue;
        }
        Song song;
        if (kept.ready() && kept.track.id == track.id) song = std::move(kept);
        kept = Song{};
        if (!song.ready() && !ahead.load(track, epoch, song)) { tries = 0; continue; }
        if (generation.load() != epoch) { tries = 0; if (song.ready()) kept = std::move(song); continue; }

        std::string why = song.error;
        bool done = false;
        int retry = song.retry;
        if (song.ready()) {
            unsigned long long skip = 0;
            bool tell = false;
            {
                std::lock_guard<std::mutex> l(m);
                if (generation.load() != epoch) { kept = std::move(song); continue; }
                Track &q = queue[current]; // title and artist from the answer when the list did not have them
                if (q.title == q.id || q.title.empty()) { q.title = song.track.title; queue_rev++; }
                if (q.artist.empty() && !song.track.artist.empty()) { q.artist = song.track.artist; queue_rev++; }
                track = q;
                if (seek_id == track.id) skip = seek_frames;
                tell = notify_songs && !skip;
                seek_id.clear();
                played = skip;
                length_s = song.length_s;
                recent.erase(std::remove_if(recent.begin(), recent.end(), [&](const Track &t) { return t.id == q.id; }), recent.end());
                recent.insert(recent.begin(), q);
                if (recent.size() > kHistoryMax) recent.pop_back();
                error.clear();
                state = Said{"Läuft", "Playing"};
                starting = false;
            }
            if (tell) console_notify("\xe2\x99\xaa " + track.title + (track.artist.empty() ? "" : " \xe2\x80\x93 " + track.artist));
            look_ahead();
            is_idle = false;
            double seeked = 0;
            bool quiet = false;
            int refused = 0;
            unsigned long long saved = played / kRate;
            int16_t out[1024 * 2];
            const std::function<bool()> skipped = [epoch] { return generation.load() != epoch; };
            done = decode_song(song, [&](const int16_t *pcm, size_t frames) {
                if (seeked > 0) skip = 0; // the decoder did the seek itself
                const size_t cut = size_t(std::min<unsigned long long>(skip, frames));
                skip -= cut; pcm += cut * 2; frames -= cut;
                while (frames) {
                    if (generation.load() != epoch) return false;
                    int vol;
                    bool hold;
                    { std::lock_guard<std::mutex> l(m); vol = volume; hold = paused; }
                    if (hold) {
                        if (!quiet) { audio_flush(); quiet = true; idle_since = std::chrono::steady_clock::now(); }
                        if (!is_idle && std::chrono::steady_clock::now() - idle_since > std::chrono::seconds(20)) { audio_idle(); is_idle = true; }
                        wait_ms(20);
                        continue;
                    }
                    quiet = is_idle = false;
                    const size_t n = std::min<size_t>(frames, 1024);
                    const int gain = vol * vol; // 0..10000, sounds like an even volume scale
                    for (size_t i = 0; i < n * 2; i++) out[i] = int16_t(int(pcm[i]) * gain / 10000);
                    if (!audio_write(out, n)) {
                        if (++refused == 20) { std::lock_guard<std::mutex> l(m); error = L("Kein Zugriff auf die Tonausgabe der Konsole (siehe ytmusic.log)", "No access to the console's audio output (see ytmusic.log)"); }
                        wait_ms(100);
                        continue;
                    }
                    if (refused) { refused = 0; std::lock_guard<std::mutex> l(m); error.clear(); }
                    pcm += n * 2; frames -= n;
                    const unsigned long long s = played.fetch_add(n) / kRate;
                    if (s >= saved + 10) { saved = s; tries = 0; save(false); look_ahead(); }
                }
                return true;
            }, why, skip ? double(skip) / kRate : 0, &seeked, skipped);
            if (!done && song.remote) song.retry = remote_retry(*song.remote);
            idle_since = std::chrono::steady_clock::now();
            retry = song.retry;
            kept = std::move(song);
        }
        if (!done && retry && generation.load() == epoch) { // no connection: skipping would not help, so wait for it with this song
            const auto now = std::chrono::steady_clock::now();
            if (!tries) tries_since = now;
            if (now - tries_since < std::chrono::seconds(retry)) {
                yt::log::line("no connection (%s): try %d", why.c_str(), ++tries);
                kept = Song{};
                {
                    std::lock_guard<std::mutex> l(m);
                    if (generation.load() != epoch) continue;
                    seek_id = track.id; seek_frames = played;
                    starting = true;
                    error = L("YouTube antwortet gerade nicht. Die App versucht es weiter.", "YouTube does not answer right now. The app keeps trying.");
                }
                bool wait = true;
                for (int i = std::min(15, 1 << std::min(tries, 4)) * 20; i > 0 && wait; i--) {
                    wait_ms(50);
                    std::lock_guard<std::mutex> l(m);
                    wait = !paused && generation.load() == epoch;
                }
                continue;
            }
        }
        {
            std::lock_guard<std::mutex> l(m);
            if (generation.load() != epoch) continue;
            tries = 0;
            size_t to = 0;
            if (done) {
                failures = 0;
                played = 0;
                if (repeat == one) continue;
                if (neighbour(+1, repeat == all, to)) current = to;
                else { paused = true; state = Said{"Ende der Warteschlange", "End of the queue"}; }
            } else { // not playable (age limit, deleted, no network): go on, but not forever
                yt::log::line("song failed: %s", why.c_str());
                // YouTube asks for a sign-in: the next song would get the same answer, so stop here
                const bool sign_in = why.find("not a bot") != std::string::npos;
                error = sign_in ? std::string(L("YouTube verlangt für deine Internetverbindung eine Anmeldung. Bitte unter Einstellungen mit YouTube anmelden. Falls ein VPN läuft: ausschalten kann auch helfen.",
                                                "YouTube asks for a sign-in on your Internet connection. Please sign in under Settings. If you use a VPN, turning it off can help too."))
                                : track.title + ": " + why;
                starting = false;
                kept = Song{};
                if (retry >= 60) { seek_id = track.id; seek_frames = played; paused = true; state = Said{"Angehalten", "Stopped"}; } // still no connection: the place is kept
                else if (played = 0; !sign_in && ++failures < 5 && neighbour(+1, repeat == all, to) && to != current) current = to;
                else { failures = 0; paused = true; state = Said{"Angehalten", "Stopped"}; }
            }
        }
        save(false);
    }
}
} // namespace

std::string json_quote(const std::string &s) {
    std::string o = "\"";
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') { o += '\\'; o += char(c); }
        else if (c < 32) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); o += b; }
        else o += char(c);
    }
    return o + '"';
}

namespace player {
void start(const std::string &data_dir) {
    dir = data_dir;
    restore();
    std::thread(run).detach();
}
unsigned play(const std::vector<Track> &tracks, const std::string &name, size_t index, bool shuffled) {
    unsigned token;
    {
        std::lock_guard<std::mutex> l(m);
        if (tracks.empty()) return 0;
        token = ++list_token;
        queue.assign(tracks.begin(), tracks.begin() + long(std::min(tracks.size(), kQueueMax)));
        if (shuffled) { shuffle = true; index = std::uniform_int_distribution<size_t>(0, queue.size() - 1)(rng); }
        current = std::min(index, queue.size() - 1);
        order.clear();
        if (shuffle) reshuffle();
        list_name = name;
        paused = false; error.clear(); failures = 0; seek_id.clear(); played = 0;
        queue_rev++;
        interrupt();
    }
    save(true);
    return token;
}
void extend(unsigned token, const std::vector<Track> &tracks) {
    {
        std::lock_guard<std::mutex> l(m);
        if (token != list_token) return; // something else is playing by now
        if (shuffle) order_pos();
        std::set<std::string> have;
        for (auto &t : queue) have.insert(t.id);
        for (auto &t : tracks) {
            if (queue.size() >= kQueueMax || !have.insert(t.id).second) continue;
            queue.push_back(t);
            if (!shuffle) continue;
            const size_t from = size_t(std::find(order.begin(), order.end(), current) - order.begin()) + 1; // somewhere after the current song
            order.insert(order.begin() + long(std::uniform_int_distribution<size_t>(std::min(from, order.size()), order.size())(rng)), queue.size() - 1);
        }
        queue_rev++;
    }
    save(true);
}
std::vector<Track> history() { std::lock_guard<std::mutex> l(m); return recent; }
std::string queue_page() { std::lock_guard<std::mutex> l(m); return "{\"rev\":" + std::to_string(queue_rev) + ",\"tracks\":" + queue_json() + "}"; }
void add(const Track &track, Where where) {
    {
        std::lock_guard<std::mutex> l(m);
        if (queue.size() >= kQueueMax) return;
        const bool empty = queue.empty();
        if (empty) { current = 0; order.clear(); list_name.clear(); }
        size_t at = where == Where::end || empty ? queue.size() : current + 1;
        insert_track(at, track);
        if (shuffle) { // in the mixed order too: right after it, or at the very end
            size_t pos = 0;
            for (size_t k = 0; k < order.size(); k++) if (order[k] == current) pos = k + 1;
            if (empty) order.assign(1, 0);
            else order.insert(where == Where::end ? order.end() : order.begin() + long(pos), at);
        }
        if (where == Where::now || empty) {
            current = at;
            paused = false; seek_id.clear(); failures = 0; played = 0;
            interrupt();
        }
        queue_rev++;
    }
    save(true);
}
bool action(const std::string &a, int v) {
    bool with_queue = false;
    if (a == "like") {
        Track t;
        { std::lock_guard<std::mutex> l(m); if (current >= queue.size()) return true; t = queue[current]; }
        std::thread([t] {
            std::string why;
            const bool ok = source_like(t.id, why);
            if (ok) catalog_forget_list("LM");
            console_notify(ok ? std::string(L("Gefällt mir: ", "Liked: ")) + t.title : why);
            if (!ok) { std::lock_guard<std::mutex> l(m); error = why; }
        }).detach();
        return true;
    }
    {
        std::lock_guard<std::mutex> l(m);
        const bool have = current < queue.size();
        size_t to = 0;
        if (a == "pause") { paused = true; if (have) state = Said{"Pausiert", "Paused"}; }
        else if (a == "resume") { if (have) { paused = false; state = Said{"Läuft", "Playing"}; } }
        else if (a == "next" || a == "prev") {
            if (!have) return true;
            if (a == "prev" && played.load() / kRate > 4) to = current; // first back to the start of the song
            else if (!neighbour(a == "next" ? 1 : -1, true, to)) return true;
            current = to; paused = false; seek_id.clear(); failures = 0; played = 0;
            interrupt();
        } else if (a == "play") {
            if (v < 0 || size_t(v) >= queue.size()) return true;
            current = size_t(v); paused = false; seek_id.clear(); failures = 0; played = 0;
            interrupt();
        } else if (a == "seek") {
            if (!have || v < 0) return true;
            seek_id = queue[current].id; seek_frames = (unsigned long long)v * kRate; played = seek_frames;
            interrupt();
        } else if (a == "volume") volume = std::clamp(v, 0, 100);
        else if (a == "shuffle") { shuffle = v != 0; if (shuffle) reshuffle(); }
        else if (a == "repeat") repeat = std::clamp(v, 0, 2);
        else if (a == "endless") endless = v != 0;
        else if (a == "notify") notify_songs = v != 0;
        else if (a == "remove") {
            if (v < 0 || size_t(v) >= queue.size()) return true;
            const size_t r = size_t(v);
            const bool playing = r == current;
            if (shuffle) order_pos();
            queue.erase(queue.begin() + long(r));
            order.erase(std::remove(order.begin(), order.end(), r), order.end());
            for (size_t &k : order) if (k > r) k--;
            if (current > r) current--;
            if (current >= queue.size()) { current = 0; if (playing) paused = true; }
            if (playing) { seek_id.clear(); played = 0; interrupt(); }
            queue_rev++; with_queue = true;
        } else if (a == "clear") {
            queue.clear(); order.clear(); current = 0; paused = true; list_name.clear(); seek_id.clear(); played = 0; length_s = 0;
            list_token++; state = Said{"Bereit", "Ready"};
            interrupt();
            queue_rev++; with_queue = true;
        } else return false;
    }
    save(with_queue);
    return true;
}
std::string status(const std::string &extra) {
    std::lock_guard<std::mutex> l(m);
    const Track t = current < queue.size() ? queue[current] : Track{};
    size_t to = 0;
    const long next = neighbour(1, repeat == all, to) ? long(to) : -1;
    std::string s = "{\"state\":" + json_quote(state.text()) + ",\"error\":" + json_quote(error) + ",\"name\":" + json_quote(list_name) +
        ",\"id\":" + json_quote(t.id) + ",\"title\":" + json_quote(t.title) + ",\"artist\":" + json_quote(t.artist) +
        ",\"index\":" + std::to_string(t.id.empty() ? -1 : long(current)) + ",\"next\":" + std::to_string(next) +
        ",\"pos\":" + std::to_string(played.load() / kRate) + ",\"len\":" + std::to_string((long)length_s) + ",\"volume\":" + std::to_string(volume) +
        ",\"starting\":" + (starting ? "true" : "false") + ",\"paused\":" + (paused ? "true" : "false") + ",\"shuffle\":" + (shuffle ? "true" : "false") +
        ",\"repeat\":" + std::to_string(repeat) + ",\"endless\":" + (endless ? "true" : "false") + ",\"notify\":" + (notify_songs ? "true" : "false") +
        ",\"rev\":" + std::to_string(queue_rev);
    return s + extra + "}";
}
void save_now() { save(true); }
} // namespace player
