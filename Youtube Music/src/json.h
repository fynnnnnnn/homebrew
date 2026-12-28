// SPDX-License-Identifier: GPL-3.0-or-later
// Reading YouTube's answers and writing our own JSON.
#pragma once
#include "third_party/yyjson/yyjson.h"
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

std::string json_quote(const std::string &s);
// At most this many bytes, never half a character. Broken bytes are left out: the reader refuses a whole file for one.
std::string utf8(const std::string &s, size_t most = std::string::npos);

namespace json {
struct Doc { // a parsed text, freed at the end of the scope; root() is null when it was not JSON
    yyjson_doc *d;
    explicit Doc(const std::string &s) : d(yyjson_read(s.data(), s.size(), 0)) {}
    ~Doc() { yyjson_doc_free(d); }
    Doc(const Doc &) = delete;
    Doc &operator=(const Doc &) = delete;
    yyjson_val *root() const { return d ? yyjson_doc_get_root(d) : nullptr; }
};
using Keys = std::vector<const char *>;
using Hits = std::vector<std::pair<std::string, yyjson_val *>>;

yyjson_val *at(yyjson_val *v, std::initializer_list<const char *> keys); // follows the keys, null when one is missing
std::string str(yyjson_val *v);                                         // empty when it is not a string
std::string text(yyjson_val *v);                                        // YouTube's {"simpleText"} or {"runs": [...]}
// Objects with one of these names anywhere in the tree, in document order; matches are not searched any deeper.
// Pages are read this way, so that changes of the layout around the interesting parts do no harm.
Hits all(yyjson_val *v, const Keys &names);
yyjson_val *first(yyjson_val *v, const char *name);
std::string continuation(yyjson_val *root); // the token for the next part of a page, empty at the end
} // namespace json
