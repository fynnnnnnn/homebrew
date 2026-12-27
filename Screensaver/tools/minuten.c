// SPDX-License-Identifier: GPL-3.0-or-later
// Sets "minuten" in the settings on the console and leaves the rest as it is. tools/minuten.ps1 writes the number into
// the mark below before sending.
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
static volatile const char wish[] = "MINUTEN=0000000000";
int main(void) {
    static char text[65536], number[16];
    const char *path = "/data/screensaver/einstellungen.txt";
    for (int i = 0; i < 10; i++) number[i] = wish[8 + i];
    char *n = number;
    while (*n == '0' && n[1] && n[1] != '.') n++;
    size_t size = 0;
    FILE *f = fopen(path, "rb");
    if (f) { size = fread(text, 1, sizeof text - 1, f); fclose(f); }
    if (size == sizeof text - 1) { printf("Einstellungen zu groß, nichts geändert\n"); return 1; }
    mkdir("/data/screensaver", 0777);
    f = fopen(path, "wb");
    if (!f) { printf("%s lässt sich nicht schreiben\n", path); return 1; }
    int done = 0;
    for (char *line = text; *line;) {
        char *end = strchr(line, '\n');
        const size_t length = end ? (size_t)(end - line) + 1 : strlen(line);
        if (!strncmp(line, "minuten", 7)) { if (!done) fprintf(f, "minuten = %s\n", n); done = 1; }
        else fwrite(line, 1, length, f);
        line += length;
    }
    if (!done) fprintf(f, "minuten = %s\n", n);
    if (fclose(f)) { printf("Fehler beim Schreiben\n"); return 1; }
    printf("minuten = %s gespeichert\n", n);
    return 0;
}
