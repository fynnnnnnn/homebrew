// SPDX-License-Identifier: GPL-3.0-or-later
// Only looks: how much room do the temporary folders have, and which of our images are there?
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/param.h>
#include <sys/stat.h>
int main(void) {
    const char *places[] = {"/system_tmp", "/temp", "/user/temp", "/data", "/user", "/mnt/shadowmnt", "/dev/shm", "/temp0"};
    for (unsigned i = 0; i < sizeof places / sizeof *places; i++) {
        struct statfs s;
        if (statfs(places[i], &s)) { printf("%-16s not there\n", places[i]); continue; }
        printf("%-16s %s on %s: %lld KB, free %lld KB, files free %lld, flags %llx\n", places[i], s.f_fstypename, s.f_mntonname, (long long)s.f_blocks * s.f_bsize / 1024, (long long)s.f_bavail * s.f_bsize / 1024, (long long)s.f_ffree, (unsigned long long)s.f_flags);
    }
    DIR *d = opendir("/system_tmp");
    long long all = 0;
    int others = 0;
    for (struct dirent *e; d && (e = readdir(d));) {
        char p[600];
        struct stat t;
        snprintf(p, sizeof p, "/system_tmp/%s", e->d_name);
        if (stat(p, &t)) continue;
        all += t.st_size;
        if (strstr(e->d_name, "scr")) printf("  %s %lld\n", e->d_name, (long long)t.st_size); else others++;
    }
    if (d) closedir(d);
    printf("%d others, %lld KB in all\n", others, all / 1024);
    const char *ids[] = {"YTMU00001", "SCRV00001"}, *roots[] = {"/user/app/%s", "/user/app/%s/sce_sys", "/user/appmeta/%s", "/system_data/priv/appmeta/%s", "/system_data/priv/appmeta/%s/icon0.png", "/user/appmeta/%s/icon0.png"}; // tiles
    for (unsigned k = 0; k < sizeof roots / sizeof *roots; k++) for (int i = 0; i < 2; i++) {
        char p[200];
        struct stat t;
        snprintf(p, sizeof p, roots[k], ids[i]);
        if (stat(p, &t)) printf("  %s: not there\n", p); else printf("  %s: %lld bytes, mode %o\n", p, (long long)t.st_size, t.st_mode);
    }
    d = opendir("/mnt/sandbox");
    for (struct dirent *e; d && (e = readdir(d));) if (strstr(e->d_name, "NPXS")) {
        char p[600];
        struct statfs s;
        for (int k = 0; k < 2; k++) {
            snprintf(p, sizeof p, "/mnt/sandbox/%s/%s", e->d_name, k ? "Temp" : "system_tmp");
            if (!statfs(p, &s)) printf("%s: %s on %s, free %lld of %lld KB\n", p, s.f_fstypename, s.f_mntonname, (long long)s.f_bavail * s.f_bsize / 1024, (long long)s.f_blocks * s.f_bsize / 1024);
        }
    }
    return 0;
}
