// SPDX-License-Identifier: GPL-3.0-or-later
#include "lang.h"
#include "lang_table.h"
#include <atomic>
#include <cstdlib>
#include <cstring>

enum { EN, DE, ES, PT, FR, IT, PL, TR, COUNT };
static const char *const CODES[COUNT] = {"en", "de", "es", "pt", "fr", "it", "pl", "tr"};
static std::atomic<int> chosen{-1};

static int find(const char *code) {
    for (int i = 0; i < COUNT; i++) if (code && !strcmp(CODES[i], code)) return i;
    return -1;
}
#ifdef VI_YTM_HOST
static int system_language() { const int l = find(getenv("YTM_LANG")); return l < 0 ? EN : l; }
#else
extern "C" int sceSystemServiceParamGetInt(int id, int *value);
static int system_language() {
    static const int known = [] {
        int id = 1;
        if (sceSystemServiceParamGetInt(1, &id)) return int(EN); // 1 = SCE_SYSTEM_SERVICE_PARAM_ID_LANG
        switch (id) {
        case 4: return int(DE);
        case 3: case 20: return int(ES); // Spain, Latin America
        case 7: case 17: return int(PT); // Portugal, Brazil
        case 2: case 22: return int(FR); // France, Canada
        case 5: return int(IT);
        case 16: return int(PL);
        case 19: return int(TR);
        default: return int(EN);
        }
    }();
    return known;
}
#endif
static int current() { const int c = chosen; return c < 0 ? system_language() : c; }

const char *ui_code() { return CODES[current()]; }
const char *ui_choice() { const int c = chosen; return c < 0 ? "" : CODES[c]; }
bool ui_choose(const char *code) {
    const int l = find(code);
    if (l < 0 && code && *code) return false;
    chosen = l;
    return true;
}
const char *ui_text(const char *de, const char *en) {
    const int l = current();
    if (l == EN) return en;
    if (l == DE) return de;
    for (const LangRow &r : LANG_TABLE) if (!strcmp(r.en, en)) {
        const char *const all[] = {r.en, de, r.es, r.pt, r.fr, r.it, r.pl, r.tr};
        return all[l];
    }
    return en;
}
