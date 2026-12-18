/* pattern_skip.h - one shared "skipped, pattern not found" line for the report text (TASK #159253, uo open.md line 15).
 *
 * Every mod (EngineFix, BossRematch, Training, CamKiProbe) finds its game targets by byte pattern and turns a feature off when the
 * pattern is missing. Each of those places calls PSkip_Note(feature, iniKey) with the names it already has in its own patch table
 * (EngineFix patches.json group + site id, BossRematch sites table group + site name, the rvas.json RVA of a Grva() lookup). No
 * feature list lives here.
 *
 * The lines go to "<this .asi name>.skipped.txt" beside the .asi. Its first line is "pid=<game process id>"; the first note of a
 * process rewrites the file, later notes append. The menu Report box (EngineFix reportsend.cpp) puts the lines of every *.skipped.txt
 * whose pid is the running game's at the top of the report text. A file from an older game run (other pid) is ignored, so a clean
 * start never shows stale lines and nothing has to clear the file.
 *
 * iniKey: the setting that turns the feature on. PSkip_IniKeyOf(name, out) looks `name` up in this .asi's own ini (every section)
 * and gives "[Section] Key" when it is a key there; callers pass the patch-table group name, so no group-to-key list exists.
 *
 * Plain C (Nioh3Training is C), Win32 only. Thread-safe (one SRW lock per module).
 *
 * Two kinds of line, each with its own cap so one cannot starve the other (#159466): named feature lines (PSkip_Note /
 * PSkip_NoteGroup: a patch-table site, usually with an ini key) at most PSKIP_MAX per process, and unnamed game-address lines
 * (PSkip_NoteAddr: a Grva() rvas.json entry missing on an unknown build, written by Verify() before any site resolves) at most
 * PSKIP_MAX_ADDR. Each kind past its cap writes one "... more" line. The reader (PSkip_TakeLines) takes one kind at a time, so
 * the Report box puts every named line before any address line.
 */
#pragma once
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __cplusplus
#define PSKIP_INLINE inline
#else
#define PSKIP_INLINE static inline
#endif

#define PSKIP_MAX 48       /* named feature lines per process */
#define PSKIP_MAX_ADDR 16  /* unnamed game-address lines per process */
#define PSKIP_PREFIX "skipped, pattern not found: "
#define PSKIP_ADDR_TAG " game address +"  /* in every PSkip_NoteAddr line, never in a named one */
enum { PSKIP_NAMED = 0, PSKIP_ADDR = 1, PSKIP_ANY = 2 };

/* "skipped, pattern not found: <feature> (<iniKey>)"; iniKey NULL / "" -> "(no ini key)". Returns the length (snprintf rules). */
PSKIP_INLINE int PSkip_Format(char* out, size_t cap, const char* feature, const char* iniKey) {
    return snprintf(out, cap, PSKIP_PREFIX "%s (%s)", feature && *feature ? feature : "?", iniKey && *iniKey ? iniKey : "no ini key");
}

/* Module state. In C++ every TU that includes this shares one copy per module (inline variables); Nioh3Training includes it once. */
typedef struct {
    SRWLOCK lock;
    int count[2], dropped[2], fileStarted;
    unsigned hash[PSKIP_MAX + PSKIP_MAX_ADDR];
    wchar_t path[MAX_PATH];  /* test override (PSkip_SetPathForTest); else <asi>.skipped.txt */
} PSkipState;
#ifdef __cplusplus
inline PSkipState g_pskip = {SRWLOCK_INIT, {0, 0}, {0, 0}, 0, {0}, {0}};
#else
static PSkipState g_pskip = {SRWLOCK_INIT, {0, 0}, {0, 0}, 0, {0}, {0}};
#endif

PSKIP_INLINE unsigned PSkip_Hash(const char* s) {
    unsigned h = 2166136261u;
    for (; *s; ++s) h = (h ^ (unsigned char)*s) * 16777619u;
    return h ? h : 1u;
}

/* path of this module with its extension replaced by `ext` (L".skipped.txt" / L".ini"); false when not found */
PSKIP_INLINE int PSkip_ModulePath(const wchar_t* ext, wchar_t* out, size_t cap) {
    HMODULE self = NULL;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)(void*)&PSkip_Hash,
                            &self))
        return 0;
    wchar_t p[MAX_PATH];
    DWORD n = GetModuleFileNameW(self, p, MAX_PATH);
    if (!n || n >= MAX_PATH) return 0;
    wchar_t* dot = wcsrchr(p, L'.');
    wchar_t* slash = wcsrchr(p, L'\\');
    if (dot && (!slash || dot > slash)) *dot = 0;
    const size_t lp = wcslen(p), le = wcslen(ext);
    if (lp + le + 1 > cap) return 0;
    memcpy(out, p, lp * sizeof(wchar_t));
    memcpy(out + lp, ext, (le + 1) * sizeof(wchar_t));
    return 1;
}

/* "[Section] Key" when `name` is a key of some section of this .asi's ini (case-insensitive, like the profile API); else out = "" */
PSKIP_INLINE const char* PSkip_IniKeyOfFile(const wchar_t* ini, const char* name, char* out, size_t cap) {
    if (cap) out[0] = 0;
    if (!ini || !name || !*name || cap < 4) return out;
    wchar_t wname[64];
    size_t i = 0;
    for (; name[i] && i < 63; ++i) wname[i] = (wchar_t)(unsigned char)name[i];
    wname[i] = 0;
    static wchar_t secs[16384];  /* section names, double-NUL list; under g_pskip.lock or single-threaded test */
    if (!GetPrivateProfileSectionNamesW(secs, (DWORD)(sizeof secs / sizeof secs[0]), ini)) return out;
    for (const wchar_t* s = secs; *s; s += wcslen(s) + 1) {
        wchar_t v[8];
        /* sentinel default: a present key (even empty) returns something other than the sentinel */
        GetPrivateProfileStringW(s, wname, L"\x1F", v, 8, ini);
        if (v[0] == 0x1F && v[1] == 0) continue;
        snprintf(out, cap, "[%ls] %s", s, name);
        return out;
    }
    return out;
}
PSKIP_INLINE const char* PSkip_IniKeyOf(const char* name, char* out, size_t cap) {
    wchar_t ini[MAX_PATH];
    if (cap) out[0] = 0;
    if (!PSkip_ModulePath(L".ini", ini, MAX_PATH)) return out;
    return PSkip_IniKeyOfFile(ini, name, out, cap);
}

PSKIP_INLINE void PSkip_SetPathForTest(const wchar_t* path) {
    AcquireSRWLockExclusive(&g_pskip.lock);
    size_t n = path ? wcslen(path) : 0;
    if (n > MAX_PATH - 1) n = MAX_PATH - 1;
    if (n) memcpy(g_pskip.path, path, n * sizeof(wchar_t));
    g_pskip.path[n] = 0;
    g_pskip.count[0] = g_pskip.count[1] = g_pskip.dropped[0] = g_pskip.dropped[1] = g_pskip.fileStarted = 0;
    ReleaseSRWLockExclusive(&g_pskip.lock);
}

PSKIP_INLINE int PSkip_Write(const char* text, int truncate) {
    HANDLE h = CreateFileW(g_pskip.path, truncate ? GENERIC_WRITE : FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                           truncate ? CREATE_ALWAYS : OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return 0;
    DWORD w = 0;
    BOOL ok = WriteFile(h, text, (DWORD)strlen(text), &w, NULL);
    CloseHandle(h);
    return ok != 0;
}

/* Record one line of `kind` (PSKIP_NAMED / PSKIP_ADDR). Same line twice in one process = written once.
 * Returns 1 when the line was written now, 0 when it was a duplicate / over its kind's cap / the file failed. */
PSKIP_INLINE int PSkip_NoteKind(const char* feature, const char* iniKey, int kind) {
    char line[320];
    PSkip_Format(line, sizeof line - 2, feature, iniKey);
    const unsigned h = PSkip_Hash(line);
    const int k = kind == PSKIP_ADDR ? 1 : 0;
    const int cap = k ? PSKIP_MAX_ADDR : PSKIP_MAX;
    int wrote = 0;
    AcquireSRWLockExclusive(&g_pskip.lock);
    const int seen = g_pskip.count[0] + g_pskip.count[1];
    for (int i = 0; i < seen; ++i)
        if (g_pskip.hash[i] == h) { ReleaseSRWLockExclusive(&g_pskip.lock); return 0; }
    if (!g_pskip.path[0]) PSkip_ModulePath(L".skipped.txt", g_pskip.path, MAX_PATH);
    if (g_pskip.path[0]) {
        if (!g_pskip.fileStarted) {
            char head[48];
            snprintf(head, sizeof head, "pid=%lu\r\n", (unsigned long)GetCurrentProcessId());
            g_pskip.fileStarted = PSkip_Write(head, 1);
        }
        if (g_pskip.fileStarted) {
            if (g_pskip.count[k] < cap) {
                g_pskip.hash[seen] = h;
                ++g_pskip.count[k];
                const size_t ll = strlen(line);  /* PSkip_Format left 2 bytes of room */
                memcpy(line + ll, "\r\n", 3);
                wrote = PSkip_Write(line, 0);
            } else if (!g_pskip.dropped[k]++) {
                PSkip_Write(k ? PSKIP_PREFIX "... more" PSKIP_ADDR_TAG "lines (see the mod log)\r\n" : PSKIP_PREFIX "... more (see the mod log)\r\n", 0);
            }
        }
    }
    ReleaseSRWLockExclusive(&g_pskip.lock);
    return wrote;
}

/* A named feature turned off because its pattern was not found. */
PSKIP_INLINE int PSkip_Note(const char* feature, const char* iniKey) { return PSkip_NoteKind(feature, iniKey, PSKIP_NAMED); }

/* A Grva() rvas.json entry missing on an unknown build (Verify()): "<mod> game address +<rva> (rvas.json[ <import>])". */
PSKIP_INLINE int PSkip_NoteAddr(const char* mod, unsigned rva, const char* iat) {
    char f[128];
    snprintf(f, sizeof f, "%s" PSKIP_ADDR_TAG "%X (rvas.json%s%s)", mod, rva, iat && *iat ? " " : "", iat && *iat ? iat : "");
    return PSkip_NoteKind(f, NULL, PSKIP_ADDR);
}

/* Note with the ini key looked up from the group name (see PSkip_IniKeyOf). feature e.g. "W1 (site W1)". */
PSKIP_INLINE int PSkip_NoteGroup(const char* feature, const char* group) {
    char key[96];
    AcquireSRWLockExclusive(&g_pskip.lock);  /* PSkip_IniKeyOfFile's static buffer */
    PSkip_IniKeyOf(group, key, sizeof key);
    ReleaseSRWLockExclusive(&g_pskip.lock);
    return PSkip_Note(feature, key);
}

/* #163749: the one call every byte-pattern / byte-guard miss makes when it turns a feature off (the rest keeps running).
 * mod = "EngineFix" / "BossRematch" / "Training" / "CamKiProbe"; feature = the name the module's log already uses; iniName = the ini
 * key (or patch-table group) that turns the feature on, looked up in this .asi's ini like PSkip_NoteGroup (NULL / "" = no key).
 * Line: "skipped, pattern not found: <mod> <feature> ([Section] Key)". Same feature twice in one process = one line. */
#ifdef N3_FRAMEPACING_DLL
int FpHostPSkipOff(const char* mod, const char* feature, const char* iniName);
#elif defined(N3_STREAMING_DLL)
int StHostPSkipOff(const char* mod, const char* feature, const char* iniName);
#elif defined(N3_FPSSHADERS_DLL)
int FsHostPSkipOff(const char* mod, const char* feature, const char* iniName);
#endif
PSKIP_INLINE int PSkip_Off(const char* mod, const char* feature, const char* iniName) {
#ifdef N3_FRAMEPACING_DLL
    /* The DLL's address would write Nioh3FramePacing.dll.skipped.txt. EngineFix writes the ASI file. */
    return FpHostPSkipOff(mod, feature, iniName);
#elif defined(N3_STREAMING_DLL)
    /* The DLL's address would write Nioh3Streaming.dll.skipped.txt. EngineFix writes the ASI file. */
    return StHostPSkipOff(mod, feature, iniName);
#elif defined(N3_FPSSHADERS_DLL)
    /* The DLL's address would write Nioh3FpsShaders.dll.skipped.txt. EngineFix writes the ASI file. */
    return FsHostPSkipOff(mod, feature, iniName);
#else
    char f[160];
    snprintf(f, sizeof f, "%s %s", mod && *mod ? mod : "?", feature && *feature ? feature : "?");
    if (!iniName || !*iniName) return PSkip_Note(f, NULL);
    return PSkip_NoteGroup(f, iniName);
#endif
}

/* fail-soft #169438: a feature whose addresses are fixed v2.02 RVAs (no byte pattern) turns off on any other game build. Same Report
 * line as a pattern miss, so a player on a new game patch sees each feature the mod could not use:
 * "skipped, pattern not found: <mod> <feature> (unknown game build) ([Section] Key)". */
PSKIP_INLINE int PSkip_UnknownBuild(const char* mod, const char* feature, const char* iniName) {
    char f[128];
    snprintf(f, sizeof f, "%s (unknown game build)", feature && *feature ? feature : "?");
    return PSkip_Off(mod, f, iniName);
}

/* Reader for reportsend: the skip lines of `kind` (PSKIP_NAMED / PSKIP_ADDR / PSKIP_ANY) of one *.skipped.txt text when its "pid="
 * header is `pid`; appended to out (cap bytes, NUL-terminated). Returns the number of lines taken. */
PSKIP_INLINE int PSkip_TakeLines(const char* fileText, unsigned long pid, char* out, size_t cap, int kind) {
    if (!fileText || strncmp(fileText, "pid=", 4)) return 0;
    char* end = NULL;
    const unsigned long fp = strtoul(fileText + 4, &end, 10);
    if (end == fileText + 4 || fp != pid) return 0;
    int n = 0;
    const char* p = strchr(fileText, '\n');
    while (p && *++p) {
        const char* e = strchr(p, '\n');
        size_t len = e ? (size_t)(e - p) : strlen(p);
        while (len && (p[len - 1] == '\r' || p[len - 1] == ' ')) --len;
        int isAddr = 0;
        for (size_t i = 0; i + sizeof(PSKIP_ADDR_TAG) - 1 <= len && !isAddr; ++i)
            isAddr = !strncmp(p + i, PSKIP_ADDR_TAG, sizeof(PSKIP_ADDR_TAG) - 1);
        if (len && !strncmp(p, PSKIP_PREFIX, sizeof(PSKIP_PREFIX) - 1) && (kind == PSKIP_ANY || isAddr == (kind == PSKIP_ADDR))) {
            size_t have = strlen(out);
            if (have + len + 3 > cap) break;
            memcpy(out + have, p, len);
            memcpy(out + have + len, "\r\n", 3);
            ++n;
        }
        p = e;
    }
    return n;
}
