#pragma once
// Who may use the web page: the console itself always, any other device after typing the code shown on the TV once.
#include <string>
void access_init(const std::string &file);
bool access_allowed(const std::string &cookies);  // the Cookie line of a request from another device
bool access_needed();                             // are new devices asked for the code?
bool access_need(bool on);                        // false: could not be saved
bool access_forget_devices();                     // every device has to enter a (new) code again
std::string access_code();                        // six digits, new at every start
// 0: right, and cookie is the value to set. -1: wrong. Above 0: too many attempts, seconds to wait
// Counted for each device (from: its address), so that nobody can lock the others out
int access_pair(const std::string &code, unsigned from, std::string &cookie);
