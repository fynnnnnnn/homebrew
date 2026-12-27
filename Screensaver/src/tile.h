// SPDX-License-Identifier: GPL-3.0-or-later
// The tile on the home screen, in the Media tab. It opens the menu. Only put there when the user asks for it.
#pragma once
#include "lang.h"
#include <string>
constexpr const char *kTileId = "SCRV00001";
inline std::string tile_json(int port) { // param.json; the names of languages are the ones of the console
    static const struct { const char *code; Language language; } names[] = {{"en-US", EN}, {"en-GB", EN}, {"de-DE", DE}, {"es-ES", ES}, {"es-419", ES}, {"pt-PT", PT}, {"pt-BR", PT}, {"fr-FR", FR}, {"fr-CA", FR}, {"it-IT", IT}, {"pl-PL", PL}, {"tr-TR", TR}};
    std::string s = std::string("{\"applicationCategoryType\":65536,\"titleId\":\"") + kTileId + "\",\"deeplinkUri\":\"http://127.0.0.1:" + std::to_string(port) + "/\",\"localizedParameters\":{\"defaultLanguage\":\"en-US\"";
    for (const auto &n : names) s += std::string(",\"") + n.code + "\":{\"titleName\":\"" + sayings[Name][n.language] + "\"}";
    return s + "}}";
}
