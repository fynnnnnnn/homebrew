// SPDX-License-Identifier: GPL-3.0-or-later
// After miami-ytradio.
#include "source.h"
#include "account.h"
#include "curl_pool.h"
#include "json.h"
#include "lang.h"
#include "retry.h"
#include "yt/decipher.hpp"
#include "yt/innertube.hpp"
#include "yt/log.hpp"
#ifndef VI_YTM_HOST
#include "console_curl.h"
#endif
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <set>
#include <thread>

namespace {
constexpr size_t kPiece = 1024 * 1024;       // asked for at once
constexpr size_t kLargest = 160 * kPiece;    // 6 hours at the lowest bitrate
constexpr size_t kComfortable = 48 * kPiece; // up to here the best quality, above it the smallest file
constexpr size_t kFirst = 256 * 1024;       // start with a short buffer, then use full pieces
constexpr size_t kWhole = 8 * kPiece;       // accept a whole song if the server ignores the range
// Of a streamed recording only a part is held, about 24 MB: the pieces up to kAhead after the reading point are fetched,
// and beyond kHeld the ones farthest from it go.
constexpr size_t kAhead = 12, kHeld = 24;

// How long a failed transfer is worth another try, in seconds
constexpr int kNoConnection = 600, kTrouble = 10;
int retry_for(bool broke_off, long status) {
    if (broke_off) return kNoConnection;
    return status == 403 || status == 429 || status >= 500 ? kTrouble : 0; // YouTube also refuses links that work a moment later
}

std::string artist_name(std::string a) { // the channel's name without what YouTube adds
    for (const std::string tail : {" - Topic", "VEVO"}) if (a.size() > tail.size() && a.compare(a.size() - tail.size(), tail.size(), tail) == 0) a.erase(a.size() - tail.size());
    while (!a.empty() && a.back() == ' ') a.pop_back();
    return a;
}
std::string clock_text(double seconds) {
    const int n = int(seconds);
    if (n <= 0) return {};
    char b[24];
    if (n >= 3600) snprintf(b, sizeof b, "%d:%02d:%02d", n / 3600, n / 60 % 60, n % 60);
    else snprintf(b, sizeof b, "%d:%02d", n / 60, n % 60);
    return b;
}

// ---------------------------------------------------------------- transfers
struct Transfer {
    std::vector<unsigned char> &out; // appended to
    size_t most;                     // out never gets larger than this
    std::function<bool()> stop;      // asked all the time
};
size_t on_data(char *p, size_t size, size_t count, void *opaque) {
    Transfer &t = *static_cast<Transfer *>(opaque);
    const size_t n = size * count;
    if (n > t.most - t.out.size() || (t.stop && t.stop())) return 0;
    t.out.insert(t.out.end(), p, p + n);
    return n;
}
int on_progress(void *opaque, curl_off_t, curl_off_t, curl_off_t, curl_off_t) {
    const Transfer &t = *static_cast<Transfer *>(opaque);
    return t.stop && t.stop();
}
// The bytes from first to last (both included)
CURLcode get_range(const std::string &url, long long first, long long last, Transfer &t, long &status) {
    status = 0;
    CURL *c = curl_take();
    if (!c) return CURLE_OUT_OF_MEMORY;
#ifndef VI_YTM_HOST
    console_curl_setup(c);
#endif
    const std::string range = std::to_string(first) + "-" + std::to_string(last);
    curl_easy_setopt(c, CURLOPT_URL, url.c_str());
    curl_easy_setopt(c, CURLOPT_RANGE, range.c_str());
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_REDIR_PROTOCOLS_STR, "https");
    curl_easy_setopt(c, CURLOPT_MAXREDIRS, 3L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 8L);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 30L);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 1024L);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 10L);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, on_data);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &t);
    curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, on_progress);
    curl_easy_setopt(c, CURLOPT_XFERINFODATA, &t);
    const CURLcode rc = curl_easy_perform(c);
    curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &status);
    curl_give(c);
    return rc;
}
std::string playable_url(const yt::Format &f, const std::string &player_js, yt::Descrambler &d, std::string &error) {
    if (!f.ciphered) return f.url;
    if (!d.ready() && !d.prepare(player_js, &error)) return {};
    return d.descramble(f.cipher_url, f.cipher_s, f.cipher_sp, &error);
}
} // namespace

std::string track_json(const Track &t) { return "[" + json_quote(t.id) + "," + json_quote(t.title) + "," + json_quote(t.artist) + "," + json_quote(t.length) + "]"; }

// ---------------------------------------------------------------- recordings in pieces
struct Remote {
    std::string url, id; // url: only the fetcher uses it once it runs
    int itag = 0;
    int64_t size = 0;
    std::mutex m; // protects the rest
    std::condition_variable changed;
    std::vector<std::vector<unsigned char>> piece;
    size_t want = 0; // the piece the player reads
    bool failed = false;
    int retry = 0;
};

namespace {
bool broke_off(long status) { return status == 0 || status == 206; }

size_t piece_at(size_t pos) { return pos < kFirst ? 0 : 1 + (pos - kFirst) / kPiece; }
size_t piece_start(size_t k) { return k ? kFirst + (k - 1) * kPiece : 0; }

bool fetch_piece(const std::shared_ptr<Remote> &r, size_t k, std::vector<unsigned char> &out, long &status) {
    const size_t first = piece_start(k), end = std::min(piece_start(k + 1), size_t(r->size));
    Transfer t{out, end - first, [&] { return r.use_count() == 1; }};
    return get_range(r->url, first, end - 1, t, status) == CURLE_OK && status == 206 && out.size() == end - first;
}
// YouTube can refuse a link after its first piece. A fresh one for the same file: same format and size, so the pieces
// stay where they were. Empty when YouTube gives none.
std::string fresh_url(const Remote &r) {
    for (const bool first_answer : {true, false}) {
        yt::InnerTube y;
        y.set_timeout(8);
        y.set_first_answer(first_answer);
        std::vector<yt::VideoInfo> answers;
        std::string error;
        if (!y.player_variants(r.id, &answers, &error)) continue;
        for (auto &a : answers) {
            yt::Descrambler d;
            for (auto &f : a.formats) {
                if (f.itag != r.itag || f.content_length != r.size) continue;
                const std::string url = playable_url(f, a.player_js_url, d, error);
                if (!url.empty()) return url;
            }
        }
    }
    return {};
}
void drop_far_pieces(Remote &r, size_t &held) { // under r.m; piece 0 with the header stays
    while (held > kHeld) {
        size_t away = 0, farthest = 0;
        for (size_t i = 1; i < r.piece.size(); i++) {
            if (r.piece[i].empty() || (i >= r.want && i < r.want + kAhead)) continue;
            const size_t distance = i > r.want ? i - r.want : r.want - i;
            if (distance >= farthest) { farthest = distance; away = i; }
        }
        if (!away) return;
        std::vector<unsigned char>().swap(r.piece[away]);
        held--;
    }
}
void fetcher(std::shared_ptr<Remote> r) {
    const size_t count = r->piece.size();
    size_t held = 1;
    int failures = 0, fresh = 0;
    while (r.use_count() > 1) { // until the song was skipped or replaced
        size_t k = count;
        {
            std::unique_lock<std::mutex> l(r->m);
            for (size_t i = r->want; i < std::min(count, r->want + kAhead) && k == count; i++) if (r->piece[i].empty()) k = i;
            if (k == count) { r->changed.wait_for(l, std::chrono::milliseconds(300)); continue; } // all there: wait for the reader
        }
        std::vector<unsigned char> got;
        long status = 0;
        if (fetch_piece(r, k, got, status)) {
            failures = 0;
            std::lock_guard<std::mutex> l(r->m);
            r->piece[k] = std::move(got);
            held++;
            drop_far_pieces(*r, held);
            r->changed.notify_all();
            if (held == count) return;
            continue;
        }
        if (r.use_count() == 1) return;
        if (status == 403 && fresh < 3) {
            fresh++;
            const std::string url = fresh_url(*r);
            yt::log::line("stream: piece %zu http 403: %s", k, url.empty() ? "no fresh link" : "fresh link");
            if (!url.empty()) { r->url = url; continue; }
        }
        if (++failures < 4) { std::this_thread::sleep_for(std::chrono::milliseconds(500 * failures)); continue; }
        yt::log::line("stream: piece %zu failed (http %ld)", k, status);
        std::lock_guard<std::mutex> l(r->m);
        r->failed = true;
        r->retry = retry_for(broke_off(status), status);
        r->changed.notify_all();
        return;
    }
    yt::log::line("stream: dropped");
}
} // namespace

int64_t remote_size(Remote &r) { return r.size; }
int remote_retry(Remote &r) { std::lock_guard<std::mutex> l(r.m); return r.retry; }
int remote_read(Remote &r, int64_t pos, uint8_t *out, int n, const std::function<bool()> &stop) {
    if (pos >= r.size) return 0;
    const size_t k = piece_at(size_t(pos)), offset = size_t(pos) - piece_start(k);
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(45);
    std::unique_lock<std::mutex> l(r.m);
    if (r.want != k) { r.want = k; r.changed.notify_all(); }
    while (r.piece[k].empty()) { // in short steps: a skipped song must not hold up the next one
        if (r.failed || stop()) return -1;
        if (std::chrono::steady_clock::now() > until) { r.retry = kNoConnection; return -1; }
        r.changed.wait_for(l, std::chrono::milliseconds(50));
    }
    const size_t have = std::min(size_t(n), r.piece[k].size() - offset);
    memcpy(out, r.piece[k].data() + offset, have);
    return int(have);
}

// ---------------------------------------------------------------- one song
namespace {
std::vector<yt::Format> pick_formats(const yt::VideoInfo &v) { // the one to try first at the front
    std::vector<yt::Format> audio;
    for (auto &f : v.formats) if (yt::is_audio_codec(f.codec) && f.content_length <= (long long)kLargest) audio.push_back(f);
    std::sort(audio.begin(), audio.end(), [](const yt::Format &a, const yt::Format &b) {
        const bool fits = a.content_length <= (long long)kComfortable, other = b.content_length <= (long long)kComfortable;
        if (fits != other) return fits;
        return fits ? a.bitrate > b.bitrate : a.content_length < b.content_length;
    });
    return audio;
}

struct Attempt { // one song, going through YouTube's answers and formats
    Song song;
    long status = 0; // of the last transfer
    std::function<bool()> stop;

    bool failed(const std::string &why, bool off) {
        song.bytes.clear();
        song.error = why;
        song.retry = retry_for(off, status);
        return false;
    }
    // The first piece shows whether the link works
    bool stream(const std::string &url, const yt::Format &f, const char *client) {
        const size_t size = size_t(f.content_length);
        std::vector<unsigned char> first;
        Transfer t{first, size <= kWhole ? size : kFirst, stop};
        const CURLcode rc = get_range(url, 0, kFirst - 1, t, status);
        if (stop()) return false;
        if (rc == CURLE_OK && status == 200 && first.size() == size) {
            song.bytes = std::move(first);
            return true;
        }
        const bool ok = rc == CURLE_OK && status == 206 && first.size() == kFirst;
        yt::log::line("stream client=%s itag=%d http=%ld size=%lld first=%zu%s", client, f.itag, status, f.content_length, first.size(), ok ? "" : ": first piece failed");
        if (!ok) return failed("YouTube audio HTTP " + std::to_string(status), broke_off(status));
        auto r = std::make_shared<Remote>();
        r->url = url;
        r->id = song.track.id;
        r->itag = f.itag;
        r->size = f.content_length;
        r->piece.resize(piece_at(size - 1) + 1);
        r->piece[0] = std::move(first);
        song.remote = r;
        std::thread(fetcher, r).detach();
        return true;
    }
    bool download(const std::string &url, const yt::Format &f, const char *client) {
        const size_t size = f.content_length > 0 ? size_t(f.content_length) : 0; // 0 = not known
        std::vector<unsigned char> &got = song.bytes;
        got.clear();
        got.reserve(size);
        CURLcode rc = CURLE_OK;
        bool complete = false;
        while (!complete && got.size() < kLargest) {
            const size_t before = got.size(), last = size ? std::min(before + kPiece, size) - 1 : before + kPiece - 1;
            Transfer t{got, kLargest, stop};
            rc = get_range(url, (long long)before, (long long)last, t, status);
            if (rc != CURLE_OK || status < 200 || status >= 300) break;
            if (status == 200) { complete = before == 0; break; } // the server sent everything at once
            if (got.size() == before) break;
            complete = size ? got.size() >= size : got.size() - before < kPiece;
        }
        yt::log::line("audio client=%s itag=%d http=%ld bytes=%zu complete=%d result=%d", client, f.itag, status, got.size(), complete, int(rc));
        if (complete && rc == CURLE_OK && !got.empty()) return true;
        return failed("YouTube audio HTTP " + std::to_string(status) + " / " + curl_easy_strerror(rc),
                      rc != CURLE_OK && rc != CURLE_WRITE_ERROR && rc != CURLE_ABORTED_BY_CALLBACK); // those two: too large, or skipped
    }
    bool answer(const yt::VideoInfo &v) {
        yt::Descrambler d;
        for (auto &f : pick_formats(v)) {
            if (stop()) return false;
            const std::string url = playable_url(f, v.player_js_url, d, song.error);
            if (url.empty()) continue;
            if (f.content_length > (long long)kFirst ? stream(url, f, v.client.c_str()) : download(url, f, v.client.c_str())) {
                if (!v.title.empty()) song.track.title = v.title;
                if (song.track.artist.empty()) song.track.artist = artist_name(v.author);
                song.length_s = v.length_s;
                song.error.clear();
                song.retry = 0;
                return true;
            }
            if (status == 403) return false; // then the other formats of this answer are refused as well
        }
        return false;
    }
};
bool wants_account(const std::string &error) { // age limit
    for (const char *word : {"age", "edad", "Sign in"}) if (error.find(word) != std::string::npos) return true;
    return false;
}
} // namespace

Song source_song(const Track &track, const std::atomic<unsigned> &generation, unsigned expected) {
    Attempt a;
    a.song.track = track;
    a.stop = [&] { return generation.load() != expected; };
    // First only the client that answered last time, then all of them, and for songs with an age limit through the account
    enum { quick, everyone, account };
    for (const int pass : {quick, everyone, account}) {
        if (a.stop()) return a.song;
        yt::InnerTube y;
        y.set_timeout(8);
        y.set_stop(a.stop);
        y.set_first_answer(pass == quick);
        if (pass == account) {
            const std::string token = wants_account(a.song.error) ? account_token() : std::string();
            if (token.empty()) break;
            y.set_access_token(token);
            yt::log::line("song: trying through the account (%s)", a.song.error.c_str());
        }
        std::vector<yt::VideoInfo> answers;
        std::string error;
        if (!y.player_variants(track.id, &answers, &error)) {
            a.song.error = error;
            a.song.retry = y.trouble() == 2 ? kNoConnection : y.trouble() ? kTrouble : 0;
            if (y.trouble() == 2) break; // nobody was reached, so nobody else will be
            continue;
        }
        for (auto &v : answers) if (a.answer(v)) return a.song;
    }
    if (a.song.error.empty()) a.song.error = L("YouTube hat kein abspielbares Audio geliefert", "YouTube offered no playable audio");
    return a.song;
}

// ---------------------------------------------------------------- lists
std::string source_id(const std::string &value) {
    if (value.size() > 160) return {};
    for (unsigned char c : value) if (!isalnum(c) && c != '_' && c != '-') return {};
    return value;
}
bool source_playlist(const std::string &id, std::string &name, std::string &error, const std::function<bool(const std::vector<Track> &)> &page) {
    name.clear();
    if (const std::string token = account_token(); !token.empty()) {
        std::string why;
        if (account_playlist(token, id, name, why, page)) { error = why; return true; }
        yt::log::line("playlist through the account failed (%s): anonymous", why.c_str());
    }
    name = public_playlist_name(id);
    yt::InnerTube y;
    y.set_timeout(8);
    std::vector<Track> tracks;
    std::set<std::string> seen, tokens;
    std::string next;
    for (int i = 0; i < kListPages && tracks.size() <= kListMax; i++) {
        yt::FeedPage part;
        const auto fetch = [&] { part = {}; return y.playlist(id, &part, next); };
        if (!(i ? with_retries(fetch) : fetch())) {
            error = !tracks.empty() ? std::string(L("Die Liste ist unvollständig: Die Verbindung zu YouTube ist abgebrochen", "The list is incomplete: the connection to YouTube broke off")) : L("YouTube hat die Playlist nicht geliefert", "YouTube did not return the playlist") + (part.error.empty() ? "" : " (" + part.error + ")");
            return !tracks.empty();
        }
        const size_t before = tracks.size();
        for (auto &item : part.items) if (item.video_id.size() == 11 && seen.insert(item.video_id).second) tracks.push_back({item.video_id, item.title, artist_name(item.author), clock_text(item.length_s)});
        if (tracks.size() > before && !page(tracks)) return true;
        next = part.continuation;
        if (next.empty() || !tokens.insert(next).second) break;
    }
    if (tracks.empty()) error = L("Die Playlist ist leer, privat oder YouTube hat sie nicht geliefert", "The playlist is empty, private, or YouTube did not return it");
    return !tracks.empty();
}
bool music_channel(const std::string &name) {
    return name.ends_with(" - Topic") || name.ends_with("VEVO");
}
std::vector<Found> source_search(const std::string &query, std::string &error) {
    std::vector<Found> out;
    std::vector<std::string> tokens{account_token()}; // signed in first, then anonymously
    if (!tokens[0].empty()) tokens.push_back({});
    for (auto &token : tokens) {
        yt::InnerTube y;
        y.set_timeout(8);
        if (!token.empty()) y.set_access_token(token);
        yt::FeedPage found;
        if (!y.search(query, &found)) { error = found.error.empty() ? L("YouTube hat nicht auf die Suche geantwortet", "YouTube did not answer the search") : found.error; continue; }
        std::set<std::string> seen;
        for (auto &item : found.items) {
            if (item.video_id.size() != 11 || item.live || item.length_s > 1200 || !music_channel(item.author) || !seen.insert(item.video_id).second) continue;
            out.push_back({item.video_id, item.title, artist_name(item.author), item.thumbnail_url});
            if (out.size() >= 20) break;
        }
        if (!out.empty()) break;
    }
    if (!out.empty()) error.clear();
    else if (error.empty()) error = L("Keine Treffer", "No results");
    yt::log::line("search: %zu songs", out.size());
    return out;
}
std::vector<Track> source_related(const std::string &id) {
    std::vector<Track> out;
    yt::InnerTube y;
    y.set_timeout(8);
    yt::FeedPage next;
    if (!y.related(id, &next)) { yt::log::line("related: %s", next.error.c_str()); return out; }
    std::set<std::string> seen{id};
    for (auto &item : next.items) {
        if (item.video_id.size() != 11 || item.live || item.length_s < 60 || item.length_s > 12 * 60 || !music_channel(item.author) || !seen.insert(item.video_id).second) continue;
        out.push_back({item.video_id, item.title, artist_name(item.author)});
        if (out.size() >= 25) break;
    }
    yt::log::line("related: %zu songs", out.size());
    return out;
}
bool source_like(const std::string &id, std::string &error) {
    const std::string token = account_token();
    if (token.empty()) { error = L("Melde dich bei YouTube an, um Songs zu liken", "Connect your YouTube account to use Like"); return false; }
    yt::InnerTube y;
    y.set_timeout(8);
    y.set_access_token(token);
    std::string why;
    if (y.like(id, &why)) return true;
    yt::log::line("like refused: %s", why.c_str());
    error = L("YouTube hat das abgelehnt (falls es so bleibt: neu anmelden)", "YouTube refused it (if it keeps happening, connect your account again)");
    return false;
}
