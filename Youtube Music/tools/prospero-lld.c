// SPDX-License-Identifier: GPL-3.0-or-later
// Windows counterpart of bin/prospero-lld from the PS5 payload SDK (a shell script there, which a
// native Windows clang cannot start). Same switches in the same order.
#include <process.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

static char *quoted(const char *s) {
    if (*s && !strpbrk(s, " \t\"")) return _strdup(s);
    char *o = malloc(strlen(s) * 2 + 3), *p = o;
    *p++ = '"';
    for (; *s; s++) {
        size_t n = 0;
        while (*s == '\\') { n++; s++; }
        const int special = *s == '"' || !*s;
        for (size_t i = 0; i < (special ? 2 * n : n); i++) *p++ = '\\';
        if (!*s) break;
        if (*s == '"') *p++ = '\\';
        *p++ = *s;
    }
    *p++ = '"';
    *p = 0;
    return o;
}

int main(int argc, char **argv) {
    char self[MAX_PATH], script[MAX_PATH + 64];
    if (!GetModuleFileNameA(NULL, self, sizeof self)) return 1;
    for (int up = 0; up < 2; up++) { // .../bin/prospero-lld.exe -> SDK folder
        char *cut = strrchr(self, '\\');
        if (!cut) return 1;
        *cut = 0;
    }
    int pie = 1, own_script = 1;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--shared") || !strcmp(argv[i], "-shared") || !strcmp(argv[i], "-r") || !strcmp(argv[i], "--static")) pie = 0;
        if (!strcmp(argv[i], "--script") || !strcmp(argv[i], "-T")) own_script = 0;
    }
    snprintf(script, sizeof script, "-T%s\\ldscripts\\elf_x86_64.x", self);
    const char **a = calloc((size_t)argc + 16, sizeof *a);
    int n = 0;
    a[n++] = "ld.lld";
    a[n++] = "-m";
    a[n++] = "elf_x86_64";
    if (pie) a[n++] = "-pie";
    if (own_script) a[n++] = quoted(script);
    a[n++] = "--eh-frame-hdr";
    a[n++] = "-z";
    a[n++] = "max-page-size=0x4000";
    a[n++] = "-mllvm";
    a[n++] = "-emulated-tls";
    for (int i = 1; i < argc; i++) a[n++] = quoted(argv[i]);
    a[n++] = "--hash-style=gnu";
    a[n] = NULL;
    const intptr_t rc = _spawnvp(_P_WAIT, "ld.lld.exe", a);
    if (rc < 0) perror("ld.lld");
    return rc < 0 ? 1 : (int)rc;
}
