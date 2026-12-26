// ct_files.h - the trials folder: <this DLL's folder>\trials, plain text files. Anyone may have put a file there, so every one is read strictly (ct_trial_calc.h):
// what is no good trial is listed with the line and the reason and otherwise left alone. Only files right in the folder, only *.txt, no links, no sub folders.
// Saving and renaming never write over a file that is there. Only the mod's own thread calls these. Needs mod_base.h's Log before it.
#pragma once
#include <windows.h>
#include "ct_trial_calc.h"
#define CT_FILES_MAX 999
#define CT_LIST 200       // more files than this are not listed
#define CT_FILE_NAME 80
typedef struct { char file[CT_FILE_NAME], title[CT_TITLE]; int weapon, steps; CtErr bad; } CtItem;  // weapon -1 = not a good trial, bad says why
typedef struct { int n, more; ULONGLONG stamp; CtItem it[CT_LIST]; } CtList;  // stamp = the folder as it was read

static void CtPath(char out[MAX_PATH + 100], const char* dir, const char* file) { snprintf(out, MAX_PATH + 100, "%s\\%s", dir, file); }
// A name that is just a file here: letters, digits, space and a few signs, .txt at the end.
static int CtFileOk(const char* f) {
    const size_t n = strlen(f);
    if (n < 5 || n >= CT_FILE_NAME || _stricmp(f + n - 4, ".txt") || *f == ' ' || *f == '.') return 0;
    for (const char* c = f; *c; ++c) if (*c < 0x20 || *c > 0x7E || strchr("\\/:*?\"<>|", *c)) return 0;
    return !strstr(f, "..");
}
static int CtLoad(const char* dir, const char* file, CtTrial* t, CtErr* e) {
    static char text[CT_FILE_MAX + 1];
    char path[MAX_PATH + 100];
    if (!CtFileOk(file)) return CtBad(e, 0, "rename the file: plain letters and digits only");
    CtPath(path, dir, file);
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (h == INVALID_HANDLE_VALUE) return CtBad(e, 0, "it cannot be opened");
    BY_HANDLE_FILE_INFORMATION i;
    DWORD n = 0;
    int ok = 0;
    if (!GetFileInformationByHandle(h, &i) || i.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)) CtBad(e, 0, "it is a link, not a file");
    else if (i.nFileSizeHigh || i.nFileSizeLow > CT_FILE_MAX) CtBad(e, 0, "the file is too big for a trial");
    else if (!ReadFile(h, text, CT_FILE_MAX + 1, &n, nullptr)) CtBad(e, 0, "it cannot be read");
    else ok = CtParse(text, n, t, e);
    CloseHandle(h);
    return ok;
}
// Changes when a file comes, goes or is changed. 0 = no folder.
static ULONGLONG CtStamp(const char* dir) {
    char p[MAX_PATH + 100];
    WIN32_FIND_DATAA d;
    ULONGLONG s = 1469598103934665603ull;
    int n = 0;
    CtPath(p, dir, "*.txt");
    HANDLE h = FindFirstFileA(p, &d);
    if (h == INVALID_HANDLE_VALUE) return GetFileAttributesA(dir) == INVALID_FILE_ATTRIBUTES ? 0 : 1;
    do {
        for (const char* c = d.cFileName; *c; ++c) s = (s ^ (uint8_t)*c) * 1099511628211ull;
        s = (s ^ d.nFileSizeLow ^ ((ULONGLONG)d.ftLastWriteTime.dwHighDateTime << 32 | d.ftLastWriteTime.dwLowDateTime)) * 1099511628211ull;
    } while (FindNextFileA(h, &d) && ++n < 5000);
    FindClose(h);
    return s | 2;
}
static int CtItemCmp(const void* a, const void* b) {
    const CtItem *x = (const CtItem*)a, *y = (const CtItem*)b;
    if (x->weapon != y->weapon) return (x->weapon < 0 ? 999 : x->weapon) - (y->weapon < 0 ? 999 : y->weapon);
    const int k = strlen(x->title) == strlen(y->title) ? 0 : (int)strlen(x->title) - (int)strlen(y->title), c = _stricmp(x->title, y->title);
    return c && k && !_strnicmp(x->title, y->title, 6) ? k : c ? c : _stricmp(x->file, y->file);  // "trial 9" before "trial 10"
}
static void CtReadList(const char* dir, CtList* l) {
    static CtTrial t;
    char p[MAX_PATH + 100];
    WIN32_FIND_DATAA d;
    memset(l, 0, sizeof *l);
    l->stamp = CtStamp(dir);
    CtPath(p, dir, "*.txt");
    HANDLE h = FindFirstFileA(p, &d);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        if (l->n >= CT_LIST) { ++l->more; if (l->more > 5000) break; continue; }
        CtItem* it = &l->it[l->n++];
        snprintf(it->file, sizeof it->file, "%s", d.cFileName);
        it->weapon = -1;
        if (strlen(d.cFileName) >= CT_FILE_NAME) { CtBad(&it->bad, 0, "the file's name is too long"); }
        else if (CtLoad(dir, it->file, &t, &it->bad)) { it->weapon = t.weapon; it->steps = t.n; snprintf(it->title, sizeof it->title, "%s", t.title); }
        for (char* c = it->file; *c; ++c) if (*c < 0x20 || *c > 0x7E) *c = '?';
    } while (FindNextFileA(h, &d));
    FindClose(h);
    qsort(l->it, (size_t)l->n, sizeof *l->it, CtItemCmp);
}

// A virus scanner or a sync program often holds a file for a moment right after it was written: again for up to five seconds (half a second was too short on a busy PC: error 32). 0 = done, else the error.
static DWORD CtRetry(const char* from, const char* to, DWORD how) {  // to null = delete from
    for (int i = 0;; ++i) {
        if (to ? MoveFileExA(from, to, how) : DeleteFileA(from)) return 0;
        const DWORD e = GetLastError();
        if (i >= 200 || (e != ERROR_SHARING_VIOLATION && e != ERROR_LOCK_VIOLATION && e != ERROR_ACCESS_DENIED)) return e;
        Sleep(25);
    }
}
// Writes t into file (a new one, or in place of old, which then goes away). 1 = done; 0 = why.
static int CtPut(const char* dir, const CtTrial* t, const char* file, const char* old, char* why, size_t whyN) {
    static char text[CT_FILE_MAX + 1];
    static CtTrial back;
    char path[MAX_PATH + 100], tmp[MAX_PATH + 100], was[MAX_PATH + 100];
    CtErr e = {};
    const int len = CtWrite(t, text, sizeof text);
    if (!len || !CtParse(text, (size_t)len, &back, &e)) { snprintf(why, whyN, "it does not make a good file (%s, line %d)", len ? e.why : "too long", e.line); return 0; }
    CtPath(tmp, dir, "new.tmp"); CtPath(path, dir, file);
    HANDLE h = CreateFileA(tmp, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD n = 0;
    const int ok = h != INVALID_HANDLE_VALUE && WriteFile(h, text, (DWORD)len, &n, nullptr) && n == (DWORD)len;
    const DWORD err = GetLastError();
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
    if (!ok) { snprintf(why, whyN, "the file could not be written (error %lu)", err); DeleteFileA(tmp); return 0; }
    const int same = old && !_stricmp(old, file);
    if (const DWORD bad = CtRetry(tmp, path, MOVEFILE_WRITE_THROUGH | (same ? MOVEFILE_REPLACE_EXISTING : 0))) { snprintf(why, whyN, "the file could not be put in the folder (error %lu)", bad); DeleteFileA(tmp); return 0; }
    if (old && !same) { CtPath(was, dir, old); if (const DWORD bad = CtRetry(was, nullptr, 0)) { snprintf(why, whyN, "the old file could not be taken away (error %lu)", bad); return 0; } }
    return 1;
}
static int CtThere(const char* dir, const char* file) { char p[MAX_PATH + 100]; CtPath(p, dir, file); return GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES; }
// Saves t as "<weapon> <n>.txt" with the first free number and makes that its title. 1 = saved, file = its name; 0 = not, why says why.
static int CtSave(const char* dir, CtTrial* t, char file[CT_FILE_NAME], char* why, size_t whyN) {
    if (!CreateDirectoryA(dir, nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) { snprintf(why, whyN, "the folder %s could not be made (error %lu)", dir, GetLastError()); return 0; }
    for (int i = 1; i <= CT_FILES_MAX; ++i) {
        snprintf(file, CT_FILE_NAME, "%s %d.txt", AoWeaponName(t->weapon), i);
        if (CtThere(dir, file)) continue;
        snprintf(t->title, sizeof t->title, "%s trial %d", AoWeaponName(t->weapon), i);
        return CtPut(dir, t, file, nullptr, why, whyN);
    }
    snprintf(why, whyN, "there are %d trials for this weapon already", CT_FILES_MAX);
    return 0;
}
// A name no trial and no file has yet: as it is, else with a number. l = the trials that are there, may be null. 1 = title and file are free.
static int CtFreeName(const char* dir, const CtList* l, const char* title, char out[CT_TITLE], char file[CT_FILE_NAME]) {
    static const char* const dev[] = {"con", "prn", "aux", "nul", "com", "lpt", "conin$", "conout$"};  // Windows gives these a meaning of their own
    for (int i = 1; i <= CT_FILES_MAX; ++i) {
        char end[12] = "";
        if (i > 1) snprintf(end, sizeof end, " (%d)", i);
        snprintf(out, CT_TITLE, "%.*s", CT_TITLE - 1 - (int)strlen(end), title);
        for (size_t n = strlen(out); n && out[n - 1] == ' ';) out[--n] = 0;
        strcat(out, end);
        int taken = 0;
        for (int k = 0; l && k < l->n && !taken; ++k) taken = l->it[k].weapon >= 0 && !_stricmp(l->it[k].title, out);
        if (taken) continue;
        snprintf(file, CT_FILE_NAME, "%s.txt", out);
        int ok = CtFileOk(file);
        for (const char* d : dev) if (const size_t n = strlen(d); !_strnicmp(file, d, n) && !(file[n] >= 'a' && file[n] <= 'z') && !(file[n] >= 'A' && file[n] <= 'Z')) ok = 0;
        if (ok) { if (CtThere(dir, file)) continue; return 1; }
        for (int k = 1; k <= CT_FILES_MAX; ++k) { snprintf(file, CT_FILE_NAME, "Pasted %d.txt", k); if (!CtThere(dir, file)) return 1; }  // a title no file can have
        return 0;
    }
    return 0;
}
// Saves a trial that came as a code. Its title gets a number if there is one of that name; nothing is written over. 1 = saved, t->title and file are the names.
static int CtSaveNew(const char* dir, const CtList* l, CtTrial* t, char file[CT_FILE_NAME], char* why, size_t whyN) {
    char title[CT_TITLE];
    if (!CreateDirectoryA(dir, nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) { snprintf(why, whyN, "the folder %s could not be made (error %lu)", dir, GetLastError()); return 0; }
    if (!CtFreeName(dir, l, t->title, title, file)) { snprintf(why, whyN, "there are too many trials of that name"); return 0; }
    snprintf(t->title, sizeof t->title, "%s", title);
    return CtPut(dir, t, file, nullptr, why, whyN);
}
// Gives a trial a new title, and the file the same name. file = the new name then.
static int CtRename(const char* dir, char file[CT_FILE_NAME], const char* title, char* why, size_t whyN) {
    static CtTrial t;
    CtErr e = {};
    char to[CT_FILE_NAME];
    if (!CtLoad(dir, file, &t, &e)) { snprintf(why, whyN, "%s", e.why); return 0; }
    snprintf(t.title, sizeof t.title, "%s", title);
    char* end = t.title + strlen(t.title);
    while (end > t.title && end[-1] == ' ') *--end = 0;
    if (!t.title[0] || t.title[0] == ' ') { snprintf(why, whyN, "a name needs a letter"); return 0; }
    snprintf(to, sizeof to, "%s.txt", t.title);
    if (!CtFileOk(to)) snprintf(to, sizeof to, "%s", file);  // the title stays as it is, the file keeps its name
    for (int i = 2; _stricmp(to, file) && CtThere(dir, to); ++i) { if (i > CT_FILES_MAX) return 0; snprintf(to, sizeof to, "%s (%d).txt", t.title, i); }
    if (!CtPut(dir, &t, to, file, why, whyN)) return 0;
    snprintf(file, CT_FILE_NAME, "%s", to);
    return 1;
}
static int CtDelete(const char* dir, const char* file) {
    char p[MAX_PATH + 100];
    if (!CtFileOk(file)) return 0;
    CtPath(p, dir, file);
    return !CtRetry(p, nullptr, 0);
}
