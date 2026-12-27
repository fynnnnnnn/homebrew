// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string>
void console_notify(const std::string &text); // a short notification on the TV
// An entry "YT Music" in the console's notifications (PS button -> Notifications). Its button opens the web page as a
// card in the Control Center, also next to a running game. false = not available on this firmware.
bool card_notice(const std::string &text, int port);
