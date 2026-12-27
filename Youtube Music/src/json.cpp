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
