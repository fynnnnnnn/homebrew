// SPDX-License-Identifier: GPL-3.0-or-later
// Small files. The sign-in and the key of the paired devices use core/save_file.hpp instead (private, forced to disk).
#pragma once
#include "net_compat.h"
#include <cstdio>
#include <dirent.h>
#include <string>

inline std::string load_file(const std::string &path, size_t most = 4u << 20) { // empty when there is none
    std::string s;
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) return s;
    char b[16384];
    for (size_t n; s.size() < most && (n = fread(b, 1, sizeof b, f)) > 0;) s.append(b, n);
    fclose(f);
    return s;
}
// Written next to it and then renamed: nobody ever sees half a file. Only one thread at a time per path.
inline bool store_file(const std::string &path, const std::string &body) {
    const std::string tmp = path + ".tmp";
    FILE *f = fopen(tmp.c_str(), "wb");
    if (!f) return false;
    bool ok = fwrite(body.data(), 1, body.size(), f) == body.size();
    if (fclose(f)) ok = false;
    if (ok && replace_file(tmp, path)) return true;
    remove(tmp.c_str());
    return false;
}
// Deletes a folder with everything in it. Links are deleted, not followed.
inline bool remove_folder(const std::string &path) {
    DIR *d = opendir(path.c_str());
    if (!d) return false;
    while (dirent *e = readdir(d)) {
        const std::string name = e->d_name, p = path + "/" + name;
        if (name == "." || name == "..") continue;
        struct stat st;
#ifdef _WIN32
        const bool found = !stat(p.c_str(), &st);
#else
        const bool found = !lstat(p.c_str(), &st);
#endif
        if (found && (st.st_mode & S_IFMT) == S_IFDIR) remove_folder(p);
        else remove(p.c_str());
    }
    closedir(d);
    return !rmdir(path.c_str());
}
