// tsv_file.h - the record files of tsv_store.h on disk (Windows): read every line, save complete or not at all. Shared by the Style Meter's
// best scores (style_meter/style_meter_game.h) and Boss Rush records (boss_rematch/bossrush/bossrush_records.h). Plain C (also C++).
// Kept apart from tsv_store.h so the pure *_calc.h headers and their tests do not pull in windows.h.
#ifndef N3_TSV_FILE_H
#define N3_TSV_FILE_H
#include "tsv_store.h"
#include <windows.h>  // (the including file picks WIN32_LEAN_AND_MEAN or not)
typedef int (*N3TsvLineFn)(const char* line, void* ctx);  // 1 = a record, 0 = skipped (a comment / blank line returns 0 too)
typedef int (*N3TsvWriteFn)(FILE* f, void* ctx);          // 0 = failed (nothing is replaced)
static inline FILE* N3TsvOpenW(const wchar_t* p, const wchar_t* mode) {
#ifdef _MSC_VER
    FILE* f = 0;
    return _wfopen_s(&f, p, mode) ? 0 : f;
#else
    return _wfopen(p, mode);
#endif
}
static inline int N3TsvIsBlank(const char* s) {
    for (; *s; ++s) if (*s != ' ' && *s != '\t' && *s != '\r' && *s != '\n') return 0;
    return 1;
}
// Every line of an open file to fn (buf holds one line: lines longer than cap - 1 are skipped whole). *bad (optional) = lines that were
// neither a record, a comment nor blank. Returns the records (fn returned 1). Closes f.
static inline int N3TsvReadFile(FILE* f, char* buf, int cap, N3TsvLineFn fn, void* ctx, int* bad) {
    int n = 0, b = 0;
    if (bad) *bad = 0;
    if (!f) return 0;
    while (fgets(buf, cap, f)) {
        const size_t len = strlen(buf);
        if (len == (size_t)cap - 1 && buf[len - 1] != '\n' && !feof(f)) {  // overlong: drop the rest of it
            int c;
            while ((c = fgetc(f)) != EOF && c != '\n') {}
            ++b;
            continue;
        }
        if (fn(buf, ctx)) ++n;
        else if (buf[0] != '#' && !N3TsvIsBlank(buf)) ++b;
    }
    fclose(f);
    if (bad) *bad = b;
    return n;
}
// -1 = no such file (or unreadable), else the records read
static inline int N3TsvReadA(const char* path, char* buf, int cap, N3TsvLineFn fn, void* ctx, int* bad) {
#ifdef _MSC_VER
    FILE* f = 0;
    if (fopen_s(&f, path, "rb")) f = 0;
#else
    FILE* f = fopen(path, "rb");
#endif
    if (bad) *bad = 0;
    return f ? N3TsvReadFile(f, buf, cap, fn, ctx, bad) : -1;
}
static inline int N3TsvReadW(const wchar_t* path, char* buf, int cap, N3TsvLineFn fn, void* ctx, int* bad) {
    FILE* f = N3TsvOpenW(path, L"rb");
    if (bad) *bad = 0;
    return f ? N3TsvReadFile(f, buf, cap, fn, ctx, bad) : -1;
}
// The complete file or the old one: <path>.tmp written and closed, then moved over <path>. 1 = saved.
static inline int N3TsvSaveW(const wchar_t* path, N3TsvWriteFn fn, void* ctx) {
    wchar_t tmp[MAX_PATH + 8];
    FILE* f;
    int ok;
    size_t n = 0;
    if (!path) return 0;
    while (path[n] && n < MAX_PATH) { tmp[n] = path[n]; ++n; }
    if (path[n]) return 0;
    memcpy(tmp + n, L".tmp", 5 * sizeof(wchar_t));
    f = N3TsvOpenW(tmp, L"wb");
    if (!f) return 0;
    ok = fn(f, ctx) != 0;
    ok = fclose(f) == 0 && ok;
    ok = ok && MoveFileExW(tmp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    if (!ok) DeleteFileW(tmp);
    return ok;
}
static inline int N3TsvSaveA(const char* path, N3TsvWriteFn fn, void* ctx) {
    wchar_t w[MAX_PATH];
    const int k = path ? MultiByteToWideChar(CP_ACP, 0, path, -1, w, MAX_PATH) : 0;
    return k > 0 ? N3TsvSaveW(w, fn, ctx) : 0;
}
#endif
