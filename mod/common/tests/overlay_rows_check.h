// overlay_rows_check.h - for a mod's own test: the rows its manifest.ini (or catalog.json) shows for an overlay are the ones its N3OvpSpec says.
// N3OvpRowsIn(&spec, "manifest.ini", 0) in the test main; 0 = right, else it prints the lines that belong there.
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../overlay_place_calc.h"
static char* OvrText(const char* path) {  // without comment lines of an ini and without any white space, so how a file is laid out does not count
    FILE* f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); const long n = ftell(f); fseek(f, 0, SEEK_SET);
    char* t = (char*)malloc((size_t)n + 1);
    t[fread(t, 1, (size_t)n, f)] = 0;
    fclose(f);
    return t;
}
static void OvrPack(char* t, int ini) {
    char* o = t; int start = 1, skip = 0;
    for (char* p = t; *p; ++p) {
        if (*p == '\n') { start = 1; skip = 0; continue; }
        if (start && ini && (*p == ';' || *p == '#')) skip = 1;
        start = 0;
        if (!skip && *p != ' ' && *p != '\t' && *p != '\r') *o++ = *p;
    }
    *o = 0;
}
static __attribute__((unused)) int N3OvpRowsIn(const N3OvpSpec* s, const char* path, int json) {
    char want[4096], packed[4096];
    char* have = OvrText(path);
    if (!have) { printf("FAIL no file %s\n", path); return 1; }
    N3OvpRows(s, json, want, sizeof want);
    memcpy(packed, want, sizeof packed);
    OvrPack(have, !json); OvrPack(packed, !json);
    const int ok = strstr(have, packed) != NULL;
    free(have);
    if (!ok) printf("FAIL %s: the size, position and opacity rows of [%s] %s are not the ones of the overlay. They are:\n\n%s\n", path, s->sec, s->name, want);
    return !ok;
}
