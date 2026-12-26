// SPDX-License-Identifier: GPL-3.0-or-later
// Cover pictures, fetched by the payload because the console's browser cannot get past a blocking DNS.
// Kept in memory and on disk, so every picture is downloaded only once.
#pragma once
#include <memory>
#include <string>
#include <vector>
void covers_start(const std::string &dir);
// The picture at about size x size pixels; nullptr when the address is not one of Google's picture servers or it failed.
std::shared_ptr<const std::string> cover_get(const std::string &url, int size);
// Downloads these in the background, so they are there when the page asks for them.
void covers_prefetch(const std::vector<std::string> &urls, int size);
