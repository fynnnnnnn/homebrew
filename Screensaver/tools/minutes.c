// SPDX-License-Identifier: GPL-3.0-or-later
// Sets "minutes" in the settings on the console and leaves the rest as it is. tools/minutes.ps1 writes the number into
// the mark below before sending.
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
static volatile const char wish[] = "MINUTES=0000000000";
int main(void) {
    static char text[65536], number[16];
    const char *path = "/data/screensaver/settings.txt", *old_path = "/data/screensaver/einstellungen.txt", *key = "minutes";
    struct stat st;
    if (stat(path, &st) && !stat(old_path, &st)) { path = old_path; key = "minuten"; } // version 1.1.0 and older
    for (int i = 0; i < 10; i++) number[i] = wish[8 + i];
    char *n = number;
    while (*n == '0' && n[1] && n[1] != '.') n++;
    size_t size = 0;
    FILE *f = fopen(path, "rb");
    if (f) { size = fread(text, 1, sizeof text - 1, f); fclose(f); }
    if (size == sizeof text - 1) { printf("The settings are too large, nothing changed\n"); return 1; }
    mkdir("/data/screensaver", 0777);
    f = fopen(path, "wb");
    if (!f) { printf("%s cannot be written\n", path); return 1; }
    int done = 0;
    for (char *line = text; *line;) {
        char *end = strchr(line, '\n');
        const size_t length = end ? (size_t)(end - line) + 1 : strlen(line);
        if (!strncmp(line, key, 7)) { if (!done) fprintf(f, "%s = %s\n", key, n); done = 1; }
        else fwrite(line, 1, length, f);
        line += length;
    }
    if (!done) fprintf(f, "%s = %s\n", key, n);
    if (fclose(f)) { printf("Writing failed\n"); return 1; }
    printf("%s = %s saved\n", key, n);
    return 0;
}
