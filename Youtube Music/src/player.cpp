// SPDX-License-Identifier: GPL-3.0-or-later
// Structure after miami-ytradio (loading, fetching ahead, endless radio), rewritten without the game part.
#include "player.h"
#include "audio_out.h"
#include "catalog.h"
#include "console.h"
#include "decode.h"
#include "files.h"
#include "json.h"
#include "lang.h"
#include "yt/log.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <future>
#include <memory>
#include <mutex>
#include <random>
#include <set>
#include <thread>

namespace {
using Clock = std::chrono::steady_clock;
constexpr unsigned kRate = 48000;
constexpr size_t kQueueMax = kListMax, kHistoryMax = 30;
enum Repeat { off = 0, all = 1, one = 2 };

std::mutex m; // protects everything down to the blank line
std::vector<Track> queue;
std::vector<size_t> order; // play order when shuffled, positions in queue
size_t current = 0;
long queue_rev = 1;
bool paused = true, shuffle = false, endless = true, notify_songs = true;
unsigned list_token = 0; // which list is in the queue right now
std::set<std::string> dropped; // songs taken out of it: the rest of a list that is still loading must not bring them back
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
std::atomic<bool> flush_wanted{false}, settings_due{false}, history_due{false};
std::mutex file_mutex;

void wait_ms(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
void interrupt() { flush_wanted = true; generation++; }

// ---------------------------------------------------------------- the queue. All of this is called under m
void jump(size_t to) { // plays this song now, from its start
    current = to;
    paused = false;
    failures = 0;
    seek_id.clear();
    played = 0;
    interrupt();
}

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
bool neighbour(int step, bool wrap, size_t &out) {
    const size_t n = queue.size();
    if (!n) return false;
    const size_t at = shuffle ? order_pos() : current;
    if (step > 0 && at + 1 >= n) { if (!wrap) return false; out = shuffle ? order[0] : 0; return true; }
    if (step < 0 && at == 0) { if (!wrap) return false; out = shuffle ? order[n - 1] : n - 1; return true; }
    const size_t to = step > 0 ? at + 1 : at - 1;
    out = shuffle ? order[to] : to;
    return true;
}
void insert_track(size_t at, const Track &t) { // at is always behind the current song
    if (shuffle) order_pos();
    queue.insert(queue.begin() + long(at), t);
    if (shuffle) for (size_t &k : order) if (k >= at) k++;
}
void remove_track(size_t at) {
    const bool playing = at == current;
    if (shuffle) order_pos();
    dropped.insert(queue[at].id);
    queue.erase(queue.begin() + long(at));
    order.erase(std::remove(order.begin(), order.end(), at), order.end());
    for (size_t &k : order) if (k > at) k--;
    if (current > at) current--;
    if (current >= queue.size()) { current = 0; if (playing) paused = true; }
    if (playing) { seek_id.clear(); played = 0; interrupt(); }
    queue_rev++;
}
// Room for n more songs: the ones played longest ago go. When none was played yet, with force the last one goes
bool make_room(size_t n, bool force) {
    while (queue.size() + n > kQueueMax) {
        const bool any_played = shuffle ? order_pos() > 0 : current > 0;
        if (!any_played && (!force || queue.size() < 2)) return false;
        remove_track(any_played ? (shuffle ? order.front() : 0) : shuffle ? order.back() : queue.size() - 1);
    }
    return true;
}
bool plays_last() { size_t to; return endless && repeat == off && current < queue.size() && !neighbour(+1, false, to); }

// ---------------------------------------------------------------- saved between starts
std::string queue_json() {
    std::string s = "[";
    for (size_t i = 0; i < queue.size(); i++) {
        if (i) s += ',';
        s += track_json(queue[i]);
    }
    return s + "]";
}
// Copies under the lock and writes outside of it: the web page never waits for the disk.
void write_files(bool with_queue) {
    std::string settings, list, seen;
    const bool with_history = history_due.exchange(false);
    std::lock_guard<std::mutex> files(file_mutex); // first, so that an older state never overwrites a newer one
    settings_due = false;
    {
        std::lock_guard<std::mutex> l(m);
        settings = "{\"index\":" + std::to_string(current) + ",\"pos\":" + std::to_string(played.load() / kRate) + ",\"volume\":" + std::to_string(volume) +
                   ",\"shuffle\":" + (shuffle ? "true" : "false") + ",\"repeat\":" + std::to_string(repeat) + ",\"endless\":" + (endless ? "true" : "false") +
                   ",\"notify\":" + (notify_songs ? "true" : "false") + ",\"name\":" + json_quote(list_name) + "}";
        if (with_queue) list = queue_json();
        if (with_history) for (auto &t : recent) seen += (seen.empty() ? "" : ",") + track_json(t);
    }
    if (with_queue) store_file(dir + "/queue.json", list);
    store_file(dir + "/settings.json", settings);
    if (with_history) store_file(dir + "/history.json", "[" + seen + "]");
}
// The queue at once. The settings within a second: dragging the volume changes them ten times a second
void save(bool with_queue) {
    if (with_queue) write_files(true);
    else settings_due = true;
}
void saver() { for (;; wait_ms(1000)) if (settings_due) write_files(false); }
void read_tracks(const char *file, std::vector<Track> &out, size_t most) {
    const std::string path = dir + "/" + file, text = load_file(path);
    if (text.empty()) return;
    const json::Doc d(utf8(text)); // up to 1.6.4 a long title could end in half a character
    if (!yyjson_is_arr(d.root())) { // not overwritten with the next song
        yt::log::line("%s cannot be read, kept as %s.broken", file, file);
        replace_file(path, path + ".broken");
        return;
    }
    size_t i, n;
    yyjson_val *v;
    yyjson_arr_foreach(d.root(), i, n, v) {
        const bool old = yyjson_is_obj(v); // format of 1.0
        const auto part = [&](size_t k, const char *name) { return json::str(old ? yyjson_obj_get(v, name) : yyjson_arr_get(v, k)); };
        const Track t{part(0, "id"), part(1, "title"), part(2, "artist"), part(3, "length")};
        if (t.id.size() == 11 && out.size() < most) out.push_back(t);
    }
}
void restore() {
    std::lock_guard<std::mutex> l(m);
    read_tracks("queue.json", queue, kQueueMax);
    read_tracks("history.json", recent, kHistoryMax);
    state = queue.empty() ? Said{"Bereit", "Ready"} : Said{"Pausiert", "Paused"};
    const json::Doc d(utf8(load_file(dir + "/settings.json")));
    const auto number = [&](const char *name, int &to, int most) { yyjson_val *v = yyjson_obj_get(d.root(), name); if (yyjson_is_int(v)) to = std::clamp(int(yyjson_get_int(v)), 0, most); };
    const auto yes_no = [&](const char *name, bool &to) { yyjson_val *v = yyjson_obj_get(d.root(), name); if (yyjson_is_bool(v)) to = yyjson_get_bool(v); };
    number("volume", volume, 100);
    number("repeat", repeat, 2);
    yes_no("shuffle", shuffle);
    yes_no("endless", endless);
    yes_no("notify", notify_songs);
    list_name = json::str(yyjson_obj_get(d.root(), "name"));
    const long long at = yyjson_get_sint(yyjson_obj_get(d.root(), "index")), pos = yyjson_get_sint(yyjson_obj_get(d.root(), "pos"));
    if (at < 0 || size_t(at) >= queue.size()) return;
    current = size_t(at);
    if (pos > 0) { seek_id = queue[current].id; seek_frames = (unsigned long long)pos * kRate; played = seek_frames; }
}

// ---------------------------------------------------------------- fetching ahead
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

std::string radio_key(const Track &t) { return t.id + " " + std::to_string(queue_rev); }
void add_related(const Track &track) { // endless radio: the last song is playing, add similar ones
    std::vector<Track> more = catalog_radio(track.id);
    if (more.empty()) more = source_related(track.id);
    size_t added = 0;
    {
        std::lock_guard<std::mutex> l(m);
        radio_busy = false;
        if (!plays_last() || queue[current].id != track.id) return; // seeking is fine, another song is not
        std::set<std::string> have;
        for (auto &t : queue) have.insert(t.id);
        std::vector<Track> fresh;
        for (auto &t : more) if (have.insert(t.id).second) fresh.push_back(t);
        make_room(fresh.size(), false);
        for (auto &t : fresh) if (queue.size() < kQueueMax) { queue.push_back(t); if (shuffle) order.push_back(queue.size() - 1); added++; }
        if (added) queue_rev++;
        else if (!more.empty()) radio_none = radio_key(track); // without an answer it is tried again
    }
    yt::log::line("endless: %zu songs added", added);
    if (added) save(true);
}

// ---------------------------------------------------------------- the player thread
class Playback {
public:
    void run() {
        for (;;) {
            if (flush_wanted.exchange(false)) audio_flush();
            epoch = generation.load();
            const Track track = wanted();
            if (track.id.empty()) { tries = 0; rest(); wait_ms(50); continue; }

            Song song;
            const bool have = obtain(track, song);
            std::string why = song.error;
            const bool done = have && song.ready() && play(song, why);
            const int retry = song.retry;
            if (song.ready()) { kept = std::move(song); idle_since = Clock::now(); }
            if (interrupted()) { tries = 0; continue; }
            if (!done && retry && try_again(track, why, retry)) { if (interrupted()) tries = 0; continue; }
            tries = 0;
            if (done) finished();
            else failed(track, why, retry);
            save(false);
        }
    }

private:
    Ahead ahead;
    Song kept; // played last: seeking and repeating without another download
    unsigned epoch = 0;
    Clock::time_point idle_since = Clock::now();
    bool released = false; // the audio output, after a while without sound
    int tries = 0;         // of the same song, while there is no connection
    Clock::time_point tries_since;
    // of the running song
    unsigned long long skip = 0; // frames to drop, when the decoder cannot start in the middle
    double decoder_start = 0;
    unsigned long long saved = 0; // the second at which the place was saved
    bool quiet = false;
    int refused = 0;
    int16_t out[1024 * 2];
    // Pausing drops what was sent but not heard yet. So the last bit is kept, and sent once more after the pause
    static constexpr size_t kKeep = 48000;
    std::vector<int16_t> sent, again; // stereo, before the volume. again: up next, from again_at on
    size_t again_at = 0;

    bool interrupted() const { return generation.load() != epoch; }
    void rest() {
        if (released || Clock::now() - idle_since < std::chrono::seconds(20)) return;
        audio_idle();
        released = true;
    }
    Track wanted() { // no id: nothing to play
        std::lock_guard<std::mutex> l(m);
        if (paused || current >= queue.size()) return {};
        const Track &t = queue[current];
        if (seek_id != t.id) { played = 0; length_s = 0; } // don't show the old song's time
        state = Said{"Wird geladen", "Loading"};
        starting = true;
        return t;
    }
    bool obtain(const Track &track, Song &song) { // false = interrupted
        if (kept.ready() && kept.track.id == track.id) song = std::move(kept);
        kept = Song{};
        return song.ready() || ahead.load(track, epoch, song);
    }
    // At the start of a song and every ten seconds, because the queue can change: have the next song ready, or find more
    void look_ahead() {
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
    }
    bool begin(const Song &song) { // false = interrupted
        std::string notice;
        {
            std::lock_guard<std::mutex> l(m);
            if (interrupted()) return false;
            Track &t = queue[current]; // title and artist from the answer when the list did not have them
            if (t.title == t.id || t.title.empty()) { t.title = song.track.title; queue_rev++; }
            if (t.artist.empty() && !song.track.artist.empty()) { t.artist = song.track.artist; queue_rev++; }
            skip = seek_id == t.id ? seek_frames : 0;
            seek_id.clear();
            played = skip;
            length_s = song.length_s;
            const Track now = t;
            recent.erase(std::remove_if(recent.begin(), recent.end(), [&](const Track &r) { return r.id == now.id; }), recent.end());
            recent.insert(recent.begin(), now);
            if (recent.size() > kHistoryMax) recent.pop_back();
            history_due = true;
            error.clear();
            state = Said{"Läuft", "Playing"};
            starting = false;
            if (notify_songs && !skip) notice = "\xe2\x99\xaa " + now.title + (now.artist.empty() ? "" : " \xe2\x80\x93 " + now.artist);
        }
        if (!notice.empty()) console_notify(notice);
        return true;
    }
    bool play(Song &song, std::string &why) { // true = played to its end
        if (!begin(song)) return false;
        look_ahead();
        released = quiet = false;
        refused = 0;
        decoder_start = 0;
        sent.clear();
        again.clear();
        again_at = 0;
        saved = played / kRate;
        const auto &bytes = song.bytes;
        const ByteReader memory = [&](int64_t pos, uint8_t *to, int n) { memcpy(to, bytes.data() + pos, size_t(n)); return n; };
        const ByteReader stream = [&](int64_t pos, uint8_t *to, int n) { return remote_read(*song.remote, pos, to, n, [this] { return interrupted(); }); };
        const bool done = decode_audio(song.remote ? remote_size(*song.remote) : int64_t(bytes.size()), song.remote ? stream : memory,
                                       [this](const int16_t *pcm, size_t frames) { return feed(pcm, frames); }, why, double(skip) / kRate, &decoder_start);
        if (!done && song.remote) song.retry = remote_retry(*song.remote);
        return done;
    }
    void take_back() { // before the flush of a pause
        const size_t n = std::min(audio_unheard(), sent.size() / 2);
        again.erase(again.begin(), again.begin() + long(again_at));
        again.insert(again.begin(), sent.end() - long(n * 2), sent.end());
        again_at = 0;
        sent.resize(sent.size() - n * 2);
        played -= n;
    }
    bool feed(const int16_t *pcm, size_t frames) { // false = interrupted
        if (decoder_start > 0) skip = 0;
        const size_t cut = size_t(std::min<unsigned long long>(skip, frames));
        skip -= cut; pcm += cut * 2; frames -= cut;
        while (frames || again_at < again.size()) {
            if (interrupted()) return false;
            int loud;
            bool hold;
            { std::lock_guard<std::mutex> l(m); loud = volume; hold = paused; }
            if (hold) {
                if (!quiet) { take_back(); audio_flush(); quiet = true; idle_since = Clock::now(); }
                rest();
                wait_ms(20);
                continue;
            }
            quiet = released = false;
            const bool repeated = again_at < again.size();
            const int16_t *from = repeated ? again.data() + again_at : pcm;
            const size_t n = std::min<size_t>(repeated ? (again.size() - again_at) / 2 : frames, 1024);
            const int gain = loud * loud; // 0..10000, sounds like an even volume scale
            for (size_t i = 0; i < n * 2; i++) out[i] = int16_t(int(from[i]) * gain / 10000);
            if (!audio_write(out, n)) {
                if (++refused == 20) { std::lock_guard<std::mutex> l(m); error = L("Kein Zugriff auf die Tonausgabe der Konsole (siehe ytmusic.log)", "No access to the console's audio output (see ytmusic.log)"); }
                wait_ms(100);
                continue;
            }
            if (refused) { refused = 0; std::lock_guard<std::mutex> l(m); error.clear(); }
            sent.insert(sent.end(), from, from + n * 2);
            if (sent.size() > kKeep * 4) sent.erase(sent.begin(), sent.end() - long(kKeep * 2));
            if (repeated) again_at += n * 2;
            else { pcm += n * 2; frames -= n; }
            const unsigned long long second = played.fetch_add(n) / kRate;
            if (second >= saved + 10) { saved = second; tries = 0; save(false); look_ahead(); }
        }
        return true;
    }
    // No connection, or YouTube is having trouble: skipping would not help, so wait for it with this song and go on at
    // the same place. false = it has been tried for long enough
    bool try_again(const Track &track, const std::string &why, int for_seconds) {
        if (!tries) tries_since = Clock::now();
        if (Clock::now() - tries_since >= std::chrono::seconds(for_seconds)) return false;
        yt::log::line("song not available (%s): try %d", why.c_str(), ++tries);
        kept = Song{};
        {
            std::lock_guard<std::mutex> l(m);
            if (interrupted()) return true;
            seek_id = track.id; seek_frames = played;
            starting = true;
            error = L("YouTube antwortet gerade nicht. Die App versucht es weiter.", "YouTube does not answer right now. The app keeps trying.");
        }
        const auto until = Clock::now() + std::chrono::seconds(std::min(15, 1 << std::min(tries, 4)));
        while (Clock::now() < until) {
            wait_ms(50);
            std::lock_guard<std::mutex> l(m);
            if (paused || interrupted()) break;
        }
        return true;
    }
    void stop_here(const Said &s) { paused = true; state = s; } // under m
    void finished() {
        std::lock_guard<std::mutex> l(m);
        if (interrupted()) return;
        failures = 0;
        played = 0;
        size_t to = 0;
        if (repeat == one) return;
        if (neighbour(+1, repeat == all, to)) current = to;
        else stop_here(Said{"Ende der Warteschlange", "End of the queue"});
    }
    void failed(const Track &track, const std::string &why, int retry) { // age limit, deleted, still no network: go on, but not forever
        yt::log::line("song failed: %s", why.c_str());
        kept = Song{};
        std::lock_guard<std::mutex> l(m);
        if (interrupted()) return;
        const auto stopped = Said{"Angehalten", "Stopped"};
        starting = false;
        error = track.title + ": " + why;
        if (retry >= 60) { seek_id = track.id; seek_frames = played; return stop_here(stopped); } // the place is kept
        played = 0;
        if (why.find("not a bot") != std::string::npos) { // the next song would get the same answer
            error = L("YouTube verlangt für deine Internetverbindung eine Anmeldung. Bitte unter Einstellungen mit YouTube anmelden. Falls ein VPN läuft: ausschalten kann auch helfen.",
                      "YouTube asks for a sign-in on your Internet connection. Please sign in under Settings. If you use a VPN, turning it off can help too.");
            failures = 0;
            return stop_here(stopped);
        }
        size_t to = 0;
        if (++failures < 5 && neighbour(+1, repeat == all, to) && to != current) { current = to; return; }
        failures = 0;
        stop_here(stopped);
    }
};
} // namespace

namespace player {
void start(const std::string &data_dir) {
    dir = data_dir;
    restore();
    std::thread([] { Playback().run(); }).detach();
    std::thread(saver).detach();
}
unsigned play(const std::vector<Track> &tracks, const std::string &name, size_t index, bool shuffled) {
    unsigned token;
    {
        std::lock_guard<std::mutex> l(m);
        if (tracks.empty()) return 0;
        token = ++list_token;
        dropped.clear();
        queue.assign(tracks.begin(), tracks.begin() + long(std::min(tracks.size(), kQueueMax)));
        if (shuffled) { shuffle = true; index = std::uniform_int_distribution<size_t>(0, queue.size() - 1)(rng); }
        jump(std::min(index, queue.size() - 1));
        order.clear();
        if (shuffle) reshuffle();
        list_name = name;
        error.clear();
        queue_rev++;
    }
    save(true);
    return token;
}
bool extend(unsigned token, const std::vector<Track> &tracks) {
    {
        std::lock_guard<std::mutex> l(m);
        if (token != list_token) return false;
        if (shuffle) order_pos();
        std::set<std::string> have;
        for (auto &t : queue) have.insert(t.id);
        for (auto &t : tracks) {
            if (queue.size() >= kQueueMax || dropped.count(t.id) || !have.insert(t.id).second) continue;
            queue.push_back(t);
            if (!shuffle) continue;
            const size_t from = size_t(std::find(order.begin(), order.end(), current) - order.begin()) + 1; // somewhere after the current song
            order.insert(order.begin() + long(std::uniform_int_distribution<size_t>(std::min(from, order.size()), order.size())(rng)), queue.size() - 1);
        }
        queue_rev++;
    }
    save(true);
    return true;
}
std::vector<Track> history() { std::lock_guard<std::mutex> l(m); return recent; }
std::string queue_page() { std::lock_guard<std::mutex> l(m); return "{\"rev\":" + std::to_string(queue_rev) + ",\"tracks\":" + queue_json() + "}"; }
bool add(const Track &track, Where where) {
    {
        std::lock_guard<std::mutex> l(m);
        if (!make_room(1, where != Where::end)) return false;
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
        if (where == Where::now || empty) jump(at);
        queue_rev++;
    }
    save(true);
    return true;
}
static void like_current() { // in the background: YouTube can take a while
    Track t;
    { std::lock_guard<std::mutex> l(m); if (current >= queue.size()) return; t = queue[current]; }
    std::thread([t] {
        std::string why;
        const bool ok = source_like(t.id, why);
        if (ok) catalog_forget_list("LM");
        console_notify(ok ? L("Gefällt mir: ", "Liked: ") + t.title : why);
        if (!ok) { std::lock_guard<std::mutex> l(m); error = why; }
    }).detach();
}
static void clear_queue() { // under m
    queue.clear();
    order.clear();
    current = 0;
    list_name.clear();
    list_token++;
    dropped.clear();
    seek_id.clear();
    played = 0;
    length_s = 0;
    paused = true;
    state = Said{"Bereit", "Ready"};
    interrupt();
    queue_rev++;
}
static size_t place_of(const std::string &id, size_t at) { // the place closest to at with this song, otherwise at
    size_t best = at, away = queue.size();
    for (size_t i = 0; i < queue.size(); i++) {
        const size_t distance = i > at ? i - at : at - i;
        if (queue[i].id == id && distance < away) { away = distance; best = i; }
    }
    return best;
}
bool action(const std::string &a, int v, const std::string &id) {
    if (a == "like") { like_current(); return true; }
    bool with_queue = false;
    {
        std::lock_guard<std::mutex> l(m);
        const bool have = current < queue.size(), valid = v >= 0 && size_t(v) < queue.size(); // v as a position in the queue
        size_t to = 0;
        if (a == "pause") { paused = true; if (have) state = Said{"Pausiert", "Paused"}; }
        else if (a == "resume") { if (have) { paused = false; state = Said{"Läuft", "Playing"}; } }
        else if (a == "next") { if (have && neighbour(+1, true, to)) jump(to); }
        else if (a == "prev") { // first back to the start of the song
            if (have && played.load() / kRate > 4) jump(current);
            else if (have && neighbour(-1, true, to)) jump(to);
        }
        else if (a == "play") { if (valid) jump(id.empty() ? size_t(v) : place_of(id, size_t(v))); }
        else if (a == "seek") { if (have && v >= 0) { seek_id = queue[current].id; seek_frames = (unsigned long long)v * kRate; played = seek_frames; interrupt(); } }
        else if (a == "volume") volume = std::clamp(v, 0, 100);
        else if (a == "shuffle") { shuffle = v != 0; if (shuffle) reshuffle(); }
        else if (a == "repeat") repeat = std::clamp(v, 0, 2);
        else if (a == "endless") endless = v != 0;
        else if (a == "notify") notify_songs = v != 0;
        else if (a == "remove") { if (valid && (id.empty() || queue[size_t(v)].id == id)) { // a second click must not hit the next song
            remove_track(size_t(v)); with_queue = true; } }
        else if (a == "clear") { clear_queue(); with_queue = true; }
        else return false;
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
void save_now() { history_due = true; save(true); }
} // namespace player
