// SPDX-License-Identifier: GPL-3.0-or-later
// Themes of the user: one folder for each, with pictures and, if wanted, a theme.txt. No console code, so the PC can test it.
// Everything in such a folder is only ever read here, in the payload. The interface of the console gets new images made from
// it in the right size, and numbers that have been checked.
#pragma once
#include "scene.h"
#include <functional>
#include <string>
#include <vector>

struct OwnEntry {
    std::string folder, name;    // name: from theme.txt, or the folder
    std::uint32_t key = 0;       // of the folder's name, for the menu
    std::uint32_t version = 0;   // another one as soon as a file changes
    int line = 0;                // of theme.txt that makes no sense, 0: none
    std::string unread;          // a picture that cannot be read
    std::string thumb;           // JPEG
};
struct OwnPlan { // what is in the folder, before the images are made
    std::string name;
    int line = 0;
    std::vector<std::string> pictures;               // files
    std::string images[scene::kOwnLayers];           // file, or one of our images
    bool whole = false;                              // pictures are not cut to fill the screen
    scene::OwnTheme theme{};
};
constexpr int kOwnThemes = 24;
bool own_folder_name(const std::string &s);
std::uint32_t own_hash(const std::string &s, std::uint32_t h = 2166136261u);
std::vector<OwnEntry> own_list(const std::string &root);        // quick: no picture is opened
OwnPlan own_plan(const std::string &folder);
// Makes the images. write(name, data): name without a folder; false if a file of that name could not be stored
using OwnWrite = std::function<bool(const std::string &, const std::string &)>;
bool own_build(const std::string &folder, std::uint32_t id, const OwnWrite &write, std::string &unread);
std::string own_image_name(std::uint32_t id, int image);         // image: from scene::kOwnFirst on
std::string own_file_name(std::uint32_t id);
std::string own_thumb(const std::string &folder);                // JPEG, 1280 x 720
int own_import(const std::string &stick, const std::string &root); // how many themes were new or have changed
bool own_remove(const std::string &root, const std::string &folder);
