// SPDX-License-Identifier: GPL-3.0-or-later
// Language of everything visible: the one chosen in the settings, otherwise the console's, otherwise English.
#pragma once
const char *ui_text(const char *de, const char *en);
const char *ui_code();                 // "en", "de", "es", "pt", "fr", "it", "pl", "tr"; also what YouTube is asked for
const char *ui_choice();               // the same when chosen in the settings, "" for automatic
bool ui_choose(const char *code);      // "" = automatic; false for a language that does not exist
static inline const char *L(const char *de, const char *en) { return ui_text(de, en); }
// A state that is kept for a while: both texts are stored and the language is chosen when it is shown
struct Said { const char *de = "", *en = ""; const char *text() const { return *en ? ui_text(de, en) : ""; } };
