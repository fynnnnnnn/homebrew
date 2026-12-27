// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string>
// The "YT Music" tile on the home screen. Only put there when the user asks for it.
void home_app_check(int port);       // is it there? For home_app_state
bool home_app_install(int port);
bool home_app_remove();              // true when there is none afterwards
bool home_app_installed();
bool home_app_takes_all();           // this firmware can only register all folders of /user/app at once
std::string home_app_state();        // for the status: "installed", "not installed", or what failed
// QR code and address for the phone, and a button to use it right on the console.
std::string app_page(const std::string &ip, int port, const std::string &code);
std::string app_icon_png();
