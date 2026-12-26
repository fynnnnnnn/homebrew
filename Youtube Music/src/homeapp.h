// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string>
// Puts the "YT Music" tile on the home screen (once; again when its files changed).
void home_app_install(int port);
std::string home_app_state(); // for the status: installed, or what failed
// QR code and address for the phone, and a button to use it right on the console.
std::string app_page(const std::string &ip, int port, const std::string &code);
std::string app_icon_png();
