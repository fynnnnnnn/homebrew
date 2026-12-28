// SPDX-License-Identifier: GPL-3.0-or-later
#include "json.h"
#include <cstdio>
#include <cstring>

std::string json_quote(const std::string &s) {
    std::string o = "\"";
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') { o += '\\'; o += char(c); }
        else if (c < 32) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); o += b; }
        else o += char(c);
    }
    return o + '"';
}

std::string utf8(const std::string &s, size_t most) {
    std::string o;
    for (size_t i = 0; i < s.size();) {
        const auto byte = [&](size_t k) { return (unsigned char)(i + k < s.size() ? s[i + k] : 0); };
        const unsigned char c = byte(0), d = byte(1);
        const size_t n = c < 0x80 ? 1 : c < 0xc2 ? 0 : c < 0xe0 ? 2 : c < 0xf0 ? 3 : c < 0xf5 ? 4 : 0;
        bool good = n && !(c == 0xe0 && d < 0xa0) && !(c == 0xed && d >= 0xa0) && !(c == 0xf0 && d < 0x90) && !(c == 0xf4 && d >= 0x90);
        for (size_t k = 1; k < n; k++) good = good && (byte(k) & 0xc0) == 0x80;
        if (!good) { i++; continue; }
        if (o.size() + n > most) break;
        o.append(s, i, n);
        i += n;
    }
    return o;
}

namespace json {
yyjson_val *at(yyjson_val *v, std::initializer_list<const char *> keys) {
    for (const char *k : keys) { if (!v) return nullptr; v = yyjson_obj_get(v, k); }
    return v;
}
std::string str(yyjson_val *v) { const char *s = yyjson_get_str(v); return s ? s : ""; }
std::string text(yyjson_val *v) {
    if (!v) return {};
    if (const char *s = yyjson_get_str(yyjson_obj_get(v, "simpleText"))) return s;
    std::string o;
    size_t i, n;
    yyjson_val *r;
    yyjson_arr_foreach(yyjson_obj_get(v, "runs"), i, n, r) o += str(yyjson_obj_get(r, "text"));
    return o;
}
static void collect(yyjson_val *v, const Keys &names, Hits &out) {
    size_t i, n;
    yyjson_val *k, *x;
    if (yyjson_is_obj(v)) {
        yyjson_obj_foreach(v, i, n, k, x) {
            const char *name = yyjson_get_str(k);
            bool hit = false;
            if (yyjson_is_obj(x)) for (const char *w : names) if (!strcmp(name, w)) { out.emplace_back(name, x); hit = true; break; }
            if (!hit) collect(x, names, out);
        }
    } else if (yyjson_is_arr(v)) {
        yyjson_arr_foreach(v, i, n, x) collect(x, names, out);
    }
}
Hits all(yyjson_val *v, const Keys &names) { Hits o; collect(v, names, o); return o; }
yyjson_val *first(yyjson_val *v, const char *name) { auto o = all(v, {name}); return o.empty() ? nullptr : o[0].second; }
std::string continuation(yyjson_val *root) {
    for (auto &c : all(root, {"nextContinuationData"})) { const std::string t = str(yyjson_obj_get(c.second, "continuation")); if (!t.empty()) return t; }
    for (auto &c : all(root, {"continuationItemRenderer"})) { const std::string t = str(yyjson_obj_get(first(c.second, "continuationCommand"), "token")); if (!t.empty()) return t; }
    return {};
}
} // namespace json
