// SPDX-License-Identifier: GPL-3.0-or-later
// Files inside the payload, made by tools/assets.py
#pragma once
#include <cstddef>
struct Asset { const char *name, *type; const unsigned char *data; std::size_t size; };
extern const Asset image_assets[], web_assets[]; // in the order of scene::image_names; name: the path on the web server
extern const unsigned image_asset_count, web_asset_count;
