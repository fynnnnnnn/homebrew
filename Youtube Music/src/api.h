// SPDX-License-Identifier: GPL-3.0-or-later
// What the web page can ask for and do.
#pragma once
#include "web.h"
#include <string>

constexpr const char *kVersion = "1.6.3";
constexpr int kHttpPort = 9301;

void api_start(const std::string &data_dir);            // also loads the language chosen in the settings
void api_audio(bool ok, const std::string &info);       // for the status
bool api_card(const std::string &text);                 // the notification that opens the page in the Control Center
web::Reply api_answer(const web::Request &q);
