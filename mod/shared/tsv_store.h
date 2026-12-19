// tsv_store.h - small local record files: one tab-separated line per record, '#' = comment, bad lines skipped, saved complete or not at
// all (a temp file beside it, then an atomic replace). Plain C (also C++). Moved here from the Style Meter's best scores
// (style_meter/style_scores.h ScCopy / ScNameCmp / the line split, style_meter_game.h ScLoadLocked / ScSaveLocked) so Boss Rush records
// (boss_rematch/bossrush/bossrush_records_calc.h) use the same code.
//   This header (pure, no Windows): N3TsvClean, N3TsvNameCmp, N3TsvSplit.
//   tsv_file.h (Windows): N3TsvReadA/W (every line to a callback; an overlong line is skipped whole and counted bad),
//   N3TsvSaveA/W (write through a callback into <path>.tmp, then MoveFileEx over <path>; the old file stays on any failure).
#ifndef N3_TSV_STORE_H
#define N3_TSV_STORE_H
#include <stdio.h>
#include <string.h>

// d = s with tabs / line breaks turned into spaces (a field never splits a line), cut to cap - 1 chars
static inline void N3TsvClean(char* d, int cap, const char* s) {
    int i = 0;
    if (cap <= 0) return;
    for (; s && s[i] && i < cap - 1; ++i) d[i] = s[i] == '\t' || s[i] == '\n' || s[i] == '\r' ? ' ' : s[i];
    d[i] = 0;
}
// case-insensitive (ASCII) compare, for name-ordered lists
static inline int N3TsvNameCmp(const char* a, const char* b) {
    for (;; ++a, ++b) {
        int x = (unsigned char)*a, y = (unsigned char)*b;
        if (x >= 'A' && x <= 'Z') x += 32;
        if (y >= 'A' && y <= 'Z') y += 32;
        if (x != y || !x) return x - y;
    }
}
// Copies line (up to its line break) into buf and splits it on tabs in place: f[0..n-1] -> the fields. Returns n (0 = empty line or a
// '#' comment). At most max fields (anything after them is ignored: newer columns appended by a later build).
static inline int N3TsvSplit(const char* line, char* buf, int cap, char** f, int max) {
    int i = 0, n = 0;
    char* p = buf;
    if (!line || !buf || cap <= 0 || max <= 0) return 0;
    for (; line[i] && line[i] != '\n' && line[i] != '\r' && i < cap - 1; ++i) buf[i] = line[i];
    buf[i] = 0;
    if (!buf[0] || buf[0] == '#') return 0;
    while (n < max) {
        char* tab;
        f[n++] = p;
        tab = strchr(p, '\t');
        if (!tab) break;
        *tab = 0;
        p = tab + 1;
    }
    return n;
}
#endif
