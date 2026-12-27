// trips_run_game.h - the run hold: a mode that plays with ANOTHER character in the player's place (Roguelike) without anything of it reaching his save. ONE
// owner: this tool. Rules and compare: trips_run_calc.h; the calls: trips_abi.h version 18; the save writers' hooks: trips_writers.h (they ask here FIRST).
//   start   the game saves (a character save into the slot's own folder counts, nothing else), and in the same moment, on the save thread, the hold begins.
//           A second save is only read: it shows what changes by itself. A thread reads the file back, copies the save folder, writes a marker.
//   inside  every save writer, the backups, the restore menu and every file call of the game that would change the save folder are answered and not done;
//           so are achievements and Steam statistics. The character is changed in memory only: his items go into the game's own stash (mode 3).
//   out     the game loads the file nobody touched: by itself, without the title screen (trips_own_load.h), or, where that does not go, at the title. The
//           next save the game wants to write is compared with that file, record by record: the same = this very save is written and the hold is over;
//           anything else = the title screen and once more, and after that nothing is written until the game is started again.
// The hold has no time limit and no other part of the tool can lift it. If the game stops here, the file is the one from before the run.
#pragma once
#include "trips_run_calc.h"
#include "../../shared/freeze_guard.h"

#include <time.h>

typedef struct { volatile LONG on; } RnFlag;
static volatile LONG g_rn_st;                    // RN_*
static RnFlag g_rn_hold, g_rn_files;             // nothing is saved / nothing in the save folder is changed. The file calls follow a second later, once the first save's backups are done
static volatile LONG g_rn_ask, g_rn_res;         // the next character save is the start's / what the compare said: 1 the same, 2 not, 3 no file to compare with
static volatile LONG g_rn_roll, g_rn_skip, g_rn_denied, g_rn_trophies;  // the thread whose rolling backup still belongs to the first save; what was held
static volatile LONG g_rn_go;                    // the thread that starts the arena for the run
static volatile LONG g_rn_job, g_rn_over;        // the copy thread: 1 at work, 2 done, 3 failed / the run is asked to end
static SRWLOCK g_rn_mx = SRWLOCK_INIT, g_rn_smx = SRWLOCK_INIT;  // the texts / one compare at a time
static struct {
    int how;                                     // N3RUN_OTHER / N3RUN_OWN_GEAR
    char owner[25], why[160], tell[200], jobWhy[160]; N3ScrollArenaReq arena; char arenaName[96];
    RnPath path; wchar_t name[40], back[310], home[300], copy[420];
    uint64_t hash; uint32_t size; uint8_t* second; volatile LONG haveSecond;
    RnMask mask[RN_MASKS]; int masks;
    SwState sw; int tries, asks, titles; uint32_t t0, tAsk, tLook, tTold, tOut, tSeen, stageMs; StState title; int doneMark, placed, again; uint32_t tDone;  // again: his save was loaded a second time
    RnFree top;                                  // what the game fills up at a world start, read before the compare in the world
} g_rn;
static int RnHeld(void) { return g_rn_hold.on != 0; }
static int RnOn(void) { return g_rn_st != RN_OFF; }
static int RnStands(void) { return g_rn_st == RN_IN || g_rn_st == RN_TITLE; }  // he is where the run put him; from RN_LOAD on he is somewhere of his own
static void RnSet(int st) { const LONG was = InterlockedExchange(&g_rn_st, st); if (was != st) Log("RUN: %s -> %s", RnName(was), RnName(st)); }
static void RnWhy(const char* why) { AcquireSRWLockExclusive(&g_rn_mx); snprintf(g_rn.why, sizeof g_rn.why, "%s", why); ReleaseSRWLockExclusive(&g_rn_mx); }
static void RnTell(const char* text) { AcquireSRWLockExclusive(&g_rn_mx); snprintf(g_rn.tell, sizeof g_rn.tell, "%s", text); ReleaseSRWLockExclusive(&g_rn_mx); }  // shown by the watch thread as soon as somebody can show it

// ---- files (any thread; this tool's own calls, the guard below sits only in the game's)
static uint8_t* RnReadFile(const wchar_t* path, uint32_t* size) {
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, 0, OPEN_EXISTING, 0, 0); LARGE_INTEGER n; DWORD got = 0; uint8_t* p = 0;
    if (h == INVALID_HANDLE_VALUE) return 0;
    if (GetFileSizeEx(h, &n) && n.QuadPart >= 0 && n.QuadPart < 0x20000000 && (p = (uint8_t*)malloc((size_t)n.QuadPart + 1)) != 0 && (!ReadFile(h, p, (DWORD)n.QuadPart, &got, 0) || got != (DWORD)n.QuadPart)) { free(p); p = 0; }
    CloseHandle(h);
    if (p) { p[got] = 0; *size = got; }
    return p;
}
static int RnWriteFile(const wchar_t* path, const void* d, uint32_t n) {  // on the disk when it answers 1
    HANDLE h = CreateFileW(path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_FLAG_WRITE_THROUGH, 0); DWORD put = 0;
    if (h == INVALID_HANDLE_VALUE) return 0;
    const int ok = WriteFile(h, d, n, &put, 0) && put == n && FlushFileBuffers(h);
    return CloseHandle(h) && ok;
}
static int RnJoin(wchar_t* out, size_t n, const wchar_t* a, const wchar_t* b) { const int k = _snwprintf(out, n - 1, L"%ls\\%ls", a, b); out[n - 1] = 0; return k > 0 && (size_t)k < n - 1; }
static void RnUtf(const wchar_t* w, char* out, int n) { if (!WideCharToMultiByte(CP_UTF8, 0, w, -1, out, n, 0, 0)) out[0] = 0; }
static int RnHome(wchar_t* out, size_t n) {  // our own folder, outside of the save folder
    wchar_t l[260]; const DWORD k = GetEnvironmentVariableW(L"LOCALAPPDATA", l, 260);
    return k && k < 260 && RnJoin(out, n, l, L"Nioh3RunHold");
}
static int RnMakeDir(const wchar_t* p) { return CreateDirectoryW(p, 0) || GetLastError() == ERROR_ALREADY_EXISTS; }
static __attribute__((noinline)) int RnStr(wchar_t* d, const wchar_t* s, size_t n) {  // 1 = whole
    __try { for (size_t i = 0; i < n; ++i) if (!(d[i] = s[i])) return 1; } __except (EXCEPTION_EXECUTE_HANDLER) {}
    d[0] = 0; return 0;
}
// depth first: each file (dir + name), then its folder. 0 = stopped
typedef int (*RnEach)(void* ctx, const wchar_t* from, const wchar_t* rel, const WIN32_FIND_DATAW* f);
static int RnWalk(const wchar_t* root, const wchar_t* rel, RnEach each, void* ctx, int depth) {
    wchar_t p[520], sub[260]; WIN32_FIND_DATAW f; int ok = 1;
    if (depth > 4) return 0;
    if (_snwprintf(p, 519, L"%ls%ls%ls\\*", root, *rel ? L"\\" : L"", rel) <= 0) return 0;
    p[519] = 0;
    HANDLE h = FindFirstFileW(p, &f);
    if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        if (!wcscmp(f.cFileName, L".") || !wcscmp(f.cFileName, L"..")) continue;
        if (_snwprintf(sub, 259, L"%ls%ls%ls", rel, *rel ? L"\\" : L"", f.cFileName) <= 0) { ok = 0; break; }
        sub[259] = 0;
        if (f.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue;
        if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ok = each(ctx, root, sub, 0) && RnWalk(root, sub, each, ctx, depth + 1) && each(ctx, 0, sub, &f);
        else ok = each(ctx, root, sub, &f);
    } while (ok && FindNextFileW(h, &f));
    if (ok && GetLastError() != ERROR_NO_MORE_FILES) ok = 0;
    FindClose(h);
    return ok;
}
static int RnAddSize(void* c, const wchar_t* from, const wchar_t* rel, const WIN32_FIND_DATAW* f) { (void)rel; if (from && f) *(uint64_t*)c += (uint64_t)f->nFileSizeHigh << 32 | f->nFileSizeLow; return 1; }
static int RnCopyOne(void* c, const wchar_t* from, const wchar_t* rel, const WIN32_FIND_DATAW* f) {  // copied, then both read again
    wchar_t a[620], b[620]; uint32_t na = 0, nb = 0;
    if (!from) return 1;
    if (!RnJoin(b, 620, (const wchar_t*)c, rel) || !RnJoin(a, 620, from, rel)) return 0;
    if (!f) return RnMakeDir(b);
    uint8_t *x = RnReadFile(a, &na), *y = 0;
    int ok = x && RnWriteFile(b, x, na) && (y = RnReadFile(b, &nb)) != 0 && na == nb && !memcmp(x, y, na);
    free(x); free(y);
    return ok;
}
static int RnDrop(void* c, const wchar_t* from, const wchar_t* rel, const WIN32_FIND_DATAW* f) {
    wchar_t a[620];
    if (!f || !RnJoin(a, 620, (const wchar_t*)c, rel)) return 1;
    return from ? DeleteFileW(a) != 0 : RemoveDirectoryW(a) != 0;
}
static void RnPrune(const wchar_t* copies) {  // the last three stay; their names are their times
    for (int guard = 0; guard < 20; ++guard) {
        wchar_t p[420], old[60] = L""; WIN32_FIND_DATAW f; int n = 0;
        if (!RnJoin(p, 420, copies, L"run-*")) return;
        HANDLE h = FindFirstFileW(p, &f);
        if (h == INVALID_HANDLE_VALUE) return;
        do if ((f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && !(f.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) && wcslen(f.cFileName) < 60) { ++n; if (!old[0] || wcscmp(f.cFileName, old) < 0) wcscpy(old, f.cFileName); } while (FindNextFileW(h, &f));
        FindClose(h);
        if (n <= 3 || !RnJoin(p, 420, copies, old) || !RnWalk(p, L"", RnDrop, p, 0) || !RemoveDirectoryW(p)) return;
    }
}
static int RnMarkPath(wchar_t* p, size_t n) { return g_rn.home[0] && RnJoin(p, n, g_rn.home, L"run.marker"); }
static int RnMarkPut(uint64_t next) {
    static RnMark m; char t[2200]; wchar_t p[420], q[420], file[360]; memset(&m, 0, sizeof m);
    if (!RnMarkPath(p, 420) || !RnJoin(q, 420, g_rn.home, L"run.marker.new") || !RnJoin(file, 360, g_rn.path.slot, g_rn.name)) return 0;
    RnUtf(file, m.file, sizeof m.file); RnUtf(g_rn.copy, m.copy, sizeof m.copy); m.hash = g_rn.hash; m.size = g_rn.size; m.next = next; m.when = (long long)time(0);
    const int n = RnMarkWrite(&m, t, sizeof t);
    return n && m.file[0] && RnWriteFile(q, t, (uint32_t)n) && MoveFileExW(q, p, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
}
static void RnMarkGone(void) { wchar_t p[420]; if (RnMarkPath(p, 420) && !DeleteFileW(p) && GetLastError() != ERROR_FILE_NOT_FOUND) Log("RUN: the marker could not be removed (%lu)", GetLastError()); }

// ---- the game's file calls: with the hold on, none of them changes anything in the save folder or the game's backup folder beside it
static int RnMine(const wchar_t* p) { return g_rn_files.on && (RnUnder(p, g_rn.path.root) || RnUnder(p, g_rn.back)); }
static int RnMineA(const char* p) { wchar_t w[520]; return g_rn_files.on && p && MultiByteToWideChar(CP_ACP, 0, p, -1, w, 520) && RnMine(w); }
static BOOL RnDeny(const char* api) {
    if (InterlockedIncrement(&g_rn_denied) <= 40) Log("RUN: the game's %s in the save folder is not done", api);
    SetLastError(ERROR_ACCESS_DENIED);
    return FALSE;
}
enum { RF_CREATEW, RF_CREATEA, RF_MOVEEX, RF_MOVE, RF_DELW, RF_DELA, RF_COPY, RF_ATTR, RF_RMDIR, RF_LINK, RF_HARD, RF_N };
static void* o_rn_f[RF_N]; static void** g_rn_slot[RF_N];
static HANDLE WINAPI h_rn_cw(LPCWSTR n, DWORD a, DWORD s, LPSECURITY_ATTRIBUTES sa, DWORD d, DWORD f, HANDLE t) {
    if (g_rn_files.on && RnOpenWrites(a, d, f) && RnMine(n)) { RnDeny("CreateFileW"); return INVALID_HANDLE_VALUE; }
    return ((HANDLE (WINAPI*)(LPCWSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE))o_rn_f[RF_CREATEW])(n, a, s, sa, d, f, t);
}
static HANDLE WINAPI h_rn_ca(LPCSTR n, DWORD a, DWORD s, LPSECURITY_ATTRIBUTES sa, DWORD d, DWORD f, HANDLE t) {
    if (g_rn_files.on && RnOpenWrites(a, d, f) && RnMineA(n)) { RnDeny("CreateFileA"); return INVALID_HANDLE_VALUE; }
    return ((HANDLE (WINAPI*)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE))o_rn_f[RF_CREATEA])(n, a, s, sa, d, f, t);
}
static BOOL WINAPI h_rn_mx(LPCWSTR a, LPCWSTR b, DWORD f) { return RnMine(a) || RnMine(b) ? RnDeny("MoveFileExW") : ((BOOL (WINAPI*)(LPCWSTR, LPCWSTR, DWORD))o_rn_f[RF_MOVEEX])(a, b, f); }
static BOOL WINAPI h_rn_mv(LPCWSTR a, LPCWSTR b) { return RnMine(a) || RnMine(b) ? RnDeny("MoveFileW") : ((BOOL (WINAPI*)(LPCWSTR, LPCWSTR))o_rn_f[RF_MOVE])(a, b); }
static BOOL WINAPI h_rn_dw(LPCWSTR a) { return RnMine(a) ? RnDeny("DeleteFileW") : ((BOOL (WINAPI*)(LPCWSTR))o_rn_f[RF_DELW])(a); }
static BOOL WINAPI h_rn_da(LPCSTR a) { return RnMineA(a) ? RnDeny("DeleteFileA") : ((BOOL (WINAPI*)(LPCSTR))o_rn_f[RF_DELA])(a); }
static BOOL WINAPI h_rn_cp(LPCWSTR a, LPCWSTR b, BOOL f) { return RnMine(b) ? RnDeny("CopyFileW") : ((BOOL (WINAPI*)(LPCWSTR, LPCWSTR, BOOL))o_rn_f[RF_COPY])(a, b, f); }
static BOOL WINAPI h_rn_at(LPCWSTR a, DWORD v) { return RnMine(a) ? RnDeny("SetFileAttributesW") : ((BOOL (WINAPI*)(LPCWSTR, DWORD))o_rn_f[RF_ATTR])(a, v); }
static BOOL WINAPI h_rn_rd(LPCWSTR a) { return RnMine(a) ? RnDeny("RemoveDirectoryW") : ((BOOL (WINAPI*)(LPCWSTR))o_rn_f[RF_RMDIR])(a); }
static BOOLEAN WINAPI h_rn_ln(LPCWSTR a, LPCWSTR b, DWORD f) { return RnMine(a) || RnMine(b) ? (BOOLEAN)RnDeny("CreateSymbolicLinkW") : ((BOOLEAN (WINAPI*)(LPCWSTR, LPCWSTR, DWORD))o_rn_f[RF_LINK])(a, b, f); }
static BOOL WINAPI h_rn_hl(LPCWSTR a, LPCWSTR b, LPSECURITY_ATTRIBUTES sa) { return RnMine(a) || RnMine(b) ? RnDeny("CreateHardLinkW") : ((BOOL (WINAPI*)(LPCWSTR, LPCWSTR, LPSECURITY_ATTRIBUTES))o_rn_f[RF_HARD])(a, b, sa); }
static const struct { const char* name; void* fn; } kRnF[RF_N] = {{"CreateFileW", (void*)h_rn_cw}, {"CreateFileA", (void*)h_rn_ca}, {"MoveFileExW", (void*)h_rn_mx}, {"MoveFileW", (void*)h_rn_mv},
    {"DeleteFileW", (void*)h_rn_dw}, {"DeleteFileA", (void*)h_rn_da}, {"CopyFileW", (void*)h_rn_cp}, {"SetFileAttributesW", (void*)h_rn_at}, {"RemoveDirectoryW", (void*)h_rn_rd}, {"CreateSymbolicLinkW", (void*)h_rn_ln}, {"CreateHardLinkW", (void*)h_rn_hl}};
// other ways to write a file: a game version that uses one of them gets no run until it is held too
static const char* const kRnOther[] = {"CreateFile2", "CreateFileTransactedW", "OpenFile", "_lcreat", "_lopen", "MoveFileA", "MoveFileExA", "MoveFileWithProgressW", "MoveFileWithProgressA", "CopyFileA", "CopyFileExW", "CopyFileExA", "CopyFile2",
    "ReplaceFileW", "ReplaceFileA", "SetFileAttributesA", "CreateHardLinkA", "CreateSymbolicLinkA", "NtCreateFile", "NtOpenFile", "ZwCreateFile", "fopen", "fopen_s", "_wfopen", "_wfopen_s", "_open", "_wopen", "_wsopen_s", "_sopen_s", "SHFileOperationW", "SHFileOperationA"};
static __attribute__((noinline)) int RnImports(const char** other) {  // the slots of kRnF in the game's import table. 1 = read through
    *other = 0;
    __try {
        const IMAGE_NT_HEADERS64* nt = (const IMAGE_NT_HEADERS64*)(B + (uintptr_t)((const IMAGE_DOS_HEADER*)B)->e_lfanew);
        const IMAGE_DATA_DIRECTORY* dd = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
        if (!dd->VirtualAddress) return 0;
        for (const IMAGE_IMPORT_DESCRIPTOR* d = (const IMAGE_IMPORT_DESCRIPTOR*)(B + dd->VirtualAddress); d->Name; ++d) {
            if (!d->OriginalFirstThunk || !d->FirstThunk) continue;
            const IMAGE_THUNK_DATA64* names = (const IMAGE_THUNK_DATA64*)(B + d->OriginalFirstThunk); void** iat = (void**)(B + d->FirstThunk);
            for (int i = 0; names[i].u1.AddressOfData; ++i) {
                if (IMAGE_SNAP_BY_ORDINAL64(names[i].u1.AddressOfData)) continue;
                const char* nm = (const char*)((const IMAGE_IMPORT_BY_NAME*)(B + names[i].u1.AddressOfData))->Name;
                for (int k = 0; k < RF_N; ++k) if (!strcmp(nm, kRnF[k].name)) { if (g_rn_slot[k] && g_rn_slot[k] != &iat[i]) { *other = nm; return 1; } g_rn_slot[k] = &iat[i]; }
                for (size_t k = 0; k < sizeof kRnOther / sizeof kRnOther[0]; ++k) if (!strcmp(nm, kRnOther[k])) { *other = nm; return 1; }
            }
        }
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static int RnSwapPtr(void** slot, void* mine, void** old) {  // chained: whoever was there is called by ours
    N3Page pg;
    if (*slot == mine) return 1;
    if (*old) return 0;  // ours is in the chain already and somebody is before it: a second time would be a ring
    if (!N3PageOpen(&pg, slot, sizeof *slot, PAGE_READWRITE)) return 0;
    for (void* cur = *slot;;) { *old = cur; MemoryBarrier(); void* const seen = InterlockedCompareExchangePointer(slot, mine, cur); if (seen == cur) break; cur = seen; }
    N3PageClose(&pg);
    return 1;
}

// ---- achievements. The game's own "unlock" writes the trophy into the save's memory and tells Steam; it is skipped as a whole. Below it Steam's own
// interface is held as well (every setting call of ISteamUserStats 013), for whatever does not go that way
static void* o_rn_trophy; static uint8_t* g_rn_trophyAt; static uint8_t g_rn_trophyIs[5];
static void h_rn_trophy(uint32_t id, uint8_t flag) {
    if (g_rn_hold.on) { if (InterlockedIncrement(&g_rn_trophies) <= 40) Log("RUN: achievement %u is not given", id); return; }
    ((void (*)(uint32_t, uint8_t))o_rn_trophy)(id, flag);
}
enum { RS_N = 7 }; static const uint8_t kRnVt[RS_N] = {2, 3, 4, 6, 7, 9, 12};  // SetStat x2, UpdateAvgRateStat, SetAchievement, ClearAchievement, StoreStats, IndicateAchievementProgress
static void** g_rn_vt; static uint8_t* g_rn_page; static void* o_rn_vt[RS_N];
static void* (*g_rn_steam)(void);  // tests: Steam's interface; 0 = the real one
static void* RnSteam(void) {
    if (g_rn_steam) return g_rn_steam();
    static const char ver[] = "STEAMUSERSTATS_INTERFACE_VERSION013";
    HMODULE m = GetModuleHandleW(L"steam_api64.dll");
    if (!m || !GdFind(B, GdImageEnd(), ver, sizeof ver, 1)) return 0;  // another version has its calls in other places
    int32_t (*user)(void) = (int32_t (*)(void))(void*)GetProcAddress(m, "SteamAPI_GetHSteamUser");
    void* (*make)(int32_t, const char*) = (void* (*)(int32_t, const char*))(void*)GetProcAddress(m, "SteamInternal_FindOrCreateUserInterface");
    __try { const int32_t u = user && make ? user() : 0; return u ? make(u, ver) : 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static int RnSteamHook(const char** why) {
    if (g_rn_vt) return 1;
    void* const o = RnSteam(); void** vt = 0;
    if (!o || !SgCopy(&vt, o, sizeof vt) || !vt) { *why = "Steam's achievements cannot be held"; return 0; }
    for (int i = 0; i < RS_N; ++i) {  // any arguments: held = answer "true", else on to Steam with everything as it came
        uint8_t* s = g_rn_page + 64 + i * 48; const uint64_t f = (uint64_t)(uintptr_t)&g_rn_hold.on;
        static const uint8_t k[] = {0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0x83, 0x38, 0x00, 0x75, 0x0E, 0xFF, 0x25, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xB0, 0x01, 0xC3};
        void* cur = 0;
        if (vt[kRnVt[i]] == (void*)s) continue;  // from a try before
        memcpy(s, k, sizeof k); memcpy(s + 2, &f, 8);
        if (!SgCopy(&cur, &vt[kRnVt[i]], sizeof cur) || !cur || o_rn_vt[i]) { *why = "Steam's achievements cannot be held"; return 0; }
        N3Page pg;
        if (!N3PageOpen(&pg, &vt[kRnVt[i]], sizeof(void*), PAGE_READWRITE)) { *why = "Steam's achievements cannot be held"; return 0; }
        for (;;) { o_rn_vt[i] = cur; memcpy(s + 21, &cur, 8); FlushInstructionCache(GetCurrentProcess(), s, 48); void* const seen = InterlockedCompareExchangePointer(&vt[kRnVt[i]], s, cur); if (seen == cur) break; cur = seen; }
        N3PageClose(&pg);
    }
    g_rn_vt = vt;
    return 1;
}

// ---- the game's own calls, read out of its script functions by name: the same shape on every version
static uint64_t g_rn_titleG, g_rn_titleF, g_rn_stashG, g_rn_stashF;
static int RnFindCalls(const char** why) {
    static GdNative n[3] = {{"System::GotoTitleMode", 0, 0, 0, 0, 0, 0}, {"Item::ReserveAllItemEdo", 0, 0, 0, 0, 0, 0}, {"System::Trophy::RequestUnlock", 0, 0, 0, 0, 0, 0}};
    if (o_rn_trophy && g_rn_titleF && g_rn_stashF) return 1;
    for (int i = 0; i < 3; ++i) n[i].fn = 0;
    if (!GdFindNatives(n, 3)) { *why = "the game's title, stash or achievement call is not found"; return 0; }
    uint8_t b[0x90]; int32_t d; uint64_t trophy = 0;
    if (GdCopy(b, n[0].fn, sizeof b)) for (int i = 0x10; i < 0x70 && !g_rn_titleF; ++i) if (b[i] == 0x48 && b[i + 1] == 0x8B && b[i + 2] == 0x0D && b[i + 7] == 0xE8) {  // mov rcx, [game] ; call
        memcpy(&d, b + i + 3, 4); g_rn_titleG = n[0].fn + i + 7 + (int64_t)d; g_rn_titleF = GdCallTarget(b + i + 7, n[0].fn + i + 7); }
    if (GdCopy(b, n[1].fn, sizeof b)) for (int i = 0x10; i < 0x60 && !g_rn_stashF; ++i) if (b[i] == 0x48 && b[i + 1] == 0x8B && b[i + 2] == 0x0D && b[i + 7] == 0xE8 && !memcmp(b + i + 12, "\x66\x85\xC0\x75\x0A\xBA\x03\x00\x00\x00\xE8", 11)) {  // ... call IsReserved ; test ax, ax ; jne ; mov edx, 3 ; call
        memcpy(&d, b + i + 3, 4); g_rn_stashG = n[1].fn + i + 7 + (int64_t)d; g_rn_stashF = GdCallTarget(b + i + 22, n[1].fn + i + 22); }
    if (GdCopy(b, n[2].fn, sizeof b)) for (int i = 0x10; i < 0x70 && !trophy; ++i) if (!memcmp(b + i, "\xB2\x01\x8B\xC8\xE8", 5)) trophy = GdCallTarget(b + i + 4, n[2].fn + i + 4);  // mov dl, 1 ; mov ecx, eax ; call
    if (!g_rn_titleF || !g_rn_stashF || !trophy) { *why = "the game's title, stash or achievement call is not recognised"; return 0; }
    if (o_rn_trophy) return 1;
    // unlock(id, flag): test ecx, ecx ; je out ; push rbx ; sub rsp, 20h. The hook goes behind the jump, over the last two (5 bytes); there the arguments are as they came
    uint8_t h[24]; if (!GdCopy(h, trophy, sizeof h)) return 0;
    const int at = h[0] != 0x85 || h[1] != 0xC9 ? 0 : h[2] == 0x74 ? 4 : h[2] == 0x0F && h[3] == 0x84 ? 8 : 0; uintptr_t dest = 0; int chained = 0;
    uint8_t* const site = (uint8_t*)(trophy + at); uint8_t head[16];
    *why = "the game's achievements cannot be held";
    if (!at || !GdCopy(head, (uintptr_t)site, sizeof head)) return 0;
    if (memcmp(head, "\x53\x48\x83\xEC\x20", 5) && !HcForeignJump(site, head, &dest)) return 0;
    if (dest) memset(head, 0xCC, sizeof head);
    if (!GdPut(site, head, 5, g_rn_page, g_rn_page + 24, (void*)h_rn_trophy, &o_rn_trophy, &chained)) { o_rn_trophy = 0; return 0; }
    if (!SgCopy(g_rn_trophyIs, site, 5)) return 0;
    g_rn_trophyAt = site; *why = 0;
    return 1;
}

// ---- every guard is on. Any thread. why: static text
static const char* RnBroken(void);
static int RnGuards(char* why, int n) {
    static SRWLOCK mx = SRWLOCK_INIT; const char *w = 0, *other = 0; int ok = 0;
    if (!SgGuards(why, n)) return 0;  // the arena's own, with the save writers (trips_writers.h)
    AcquireSRWLockExclusive(&mx);
    do {
        if (!g_rn_page && !(g_rn_page = HcNearPage((const uint8_t*)(B + Grva(0x5B6F37)), 0x1000))) { w = "no memory near the game code"; break; }
        if (!RnFindCalls(&w)) break;
        if (g_gd_isRes == 0) { w = "the game's item stash is not recognised"; break; }
        if (!RnImports(&other)) { w = "the game's file calls cannot be read"; break; }
        if (other) { Log("RUN: this game version writes files with %s", other); w = "this game version can write files in a way that is not held"; break; }
        for (int i = 0; i < RF_N && !w; ++i) if (g_rn_slot[i] && !RnSwapPtr(g_rn_slot[i], kRnF[i].fn, &o_rn_f[i])) w = "the game's file calls cannot be held";
        if (!w && (!g_rn_slot[RF_CREATEW] || !g_rn_slot[RF_DELW] || !g_rn_slot[RF_MOVEEX])) w = "the game's file calls are not found";
        if (w || !RnSteamHook(&w)) break;
        ok = 1;
    } while (0);
    if (ok && (w = RnBroken()) != 0) ok = 0;
    ReleaseSRWLockExclusive(&mx);
    if (!ok) snprintf(why, (size_t)n, "%s", w ? w : "your character cannot be protected on this game version");
    return ok;
}
static __attribute__((noinline)) const char* RnBroken(void) {  // 0 = every guard still stands
    __try {
        for (int i = 0; i < 6; ++i) if (g_wr_at[i] && memcmp((const void*)(B + g_wr_at[i]), g_wr_is[i], 5)) return "a save guard was replaced by another mod";
        for (int i = 0; i < RF_N; ++i) if (g_rn_slot[i] && *g_rn_slot[i] != kRnF[i].fn) return "a file guard was replaced by another mod";
        if (memcmp(g_rn_trophyAt, g_rn_trophyIs, 5)) return "the achievement guard was replaced by another mod";
        for (int i = 0; i < RS_N; ++i) if (g_rn_vt[kRnVt[i]] != (void*)(g_rn_page + 64 + i * 48)) return "the Steam guard was replaced by another mod";
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return "a guard cannot be read"; }
}

#include "trips_own_load.h"
// ---- the game's save thread (trips_writers.h asks these first)
static void RnToldOne(void* ctx, uint32_t rec, const RnRec* a, const RnRec* b, uint32_t off) {  // the first ones go into the log: test T4 reads them there
    int* const n = (int*)ctx;
    if (++*n <= 60) Log("RUN: record %u (%08X) differs: %u / %u bytes, from byte %u on", rec, a->hash, a->size, b->size, off);
}
static int RnDump(const char* name, const uint8_t* buf, uint32_t size, int plain);
static int RnCompare(const uint8_t* buf, uint32_t size) {  // g_rn_res' values. buf: the file the game wants to write
    wchar_t file[360]; uint32_t n = 0; int told = 0, res = 2; RnResult r; memset(&r, 0, sizeof r);
    if (!RnJoin(file, 360, g_rn.path.slot, g_rn.name)) return 2;
    uint8_t *own = RnReadFile(file, &n), *now = (uint8_t*)malloc(size ? size : 1); const uint64_t h = own ? RnHash(own, n) : 0;
    if (!own) { Log("RUN: %ls has no save to compare with", file); res = 3; }
    else if (!now) r.why = "no memory";
    else {
        memcpy(now, buf, size);
        if (h != g_rn.hash && !g_rn.doneMark) r.why = "the file is not the one from before the run any more";
        else if (N3SvOpen(own, n) != N3SV_USER || !N3SvWhole(own, n) || N3SvOpen(now, size) != N3SV_USER || !N3SvWhole(now, size)) r.why = "a save that cannot be read";
        else if (!RnSameIn(own, now, g_rn.mask, g_rn.masks, kRnLoad, (int)(sizeof kRnLoad / sizeof kRnLoad[0]), &g_rn.top, RnToldOne, &told, &r)) { RnDump("compare-own", own, n, 1); RnDump("compare-now", now, size, 1); }
        else res = 1;
    }
    free(own); free(now);
    if (res != 3) Log("RUN: compared with %ls: %s; %d records, %d differ, %d of them may; %d list(s) only in another order", file, res == 1 ? "the same character" : r.why ? r.why : "?", r.records, r.differ + r.excused, r.excused, r.order);
    if (res == 1 && (r.topped || r.counted)) Log("RUN: of these the world changed: %d with elixirs or ammo it filled up, %d with counters", r.topped, r.counted);
    return res;
}
// tests T2 and T4 read what the game would have saved: [folder]\captures\<name>.dec, readable (re/scripts_re/savediff.py)
static volatile LONG g_rn_cap, g_rn_capAsk; static char g_rn_capName[32];
static int RnDump(const char* name, const uint8_t* buf, uint32_t size, int plain) {
    wchar_t d[340], f[420], w[40]; uint8_t* c = 0; int ok = 0;
    if (_snwprintf(w, 39, L"%hs.dec", name) <= 0) return 0;
    w[39] = 0;
    if (!RnMakeDir(g_rn.home) || !RnJoin(d, 340, g_rn.home, L"captures") || !RnMakeDir(d) || !RnJoin(f, 420, d, w)) return 0;
    if (plain) ok = RnWriteFile(f, buf, size);
    else if ((c = (uint8_t*)malloc(size)) != 0) { memcpy(c, buf, size); ok = N3SvOpen(c, size) == N3SV_USER && RnWriteFile(f, c, size); free(c); }
    Log("RUN: capture %s: %s", name, ok ? "written" : "NOT written");
    return ok;
}
// The system save is no character and nothing compares it before it is written. What it would change is told: held ones during the run, and the first one after it
static volatile LONG g_rn_sysTold, g_rn_sysAfter;
static void RnSysTell(const wchar_t* dir, const wchar_t* name, const void* buf, uint32_t size, const char* when) {
    wchar_t f[360]; uint32_t n = 0, first = 0, bytes = 0; const size_t d = wcslen(dir);
    if (_snwprintf(f, 359, d && RnLow(dir[d - 1]) == L'\\' ? L"%ls%ls" : L"%ls\\%ls", dir, name) <= 0) return;
    f[359] = 0;
    uint8_t *a = RnReadFile(f, &n), *b = (uint8_t*)malloc(size);
    if (b) memcpy(b, buf, size);
    if (!a || !b || N3SvOpen(a, n) != N3SV_SYSTEM || N3SvOpen(b, size) != N3SV_SYSTEM) Log("RUN: system save %s: cannot be compared", when);
    else if (n != size) Log("RUN: system save %s: %u bytes, the file has %u", when, size, n);
    else {
        for (uint32_t i = N3SV_HDR; i < n; ++i) if (a[i] != b[i] && !bytes++) first = i;
        Log(bytes ? "RUN: system save %s: not the same as the file in %u of %u bytes, from byte 0x%X on" : "RUN: system save %s: the same as the file", when, bytes, n, first);
    }
    free(a); free(b);
}
static void RnSysSeen(void* dir, void* name, void* buf, uint32_t size, const char* when) {
    wchar_t wd[300], nm[40];
    if (dir && name && buf && RnStr(wd, (const wchar_t*)dir, 300) && RnStr(nm, (const wchar_t*)name, 40)) RnSysTell(wd, nm, buf, size, when);
}
static void RnSysNext(void* dir, void* name, void* buf, uint32_t size) {  // no run any more: the first one after it
    if (g_rn_sysAfter && buf && N3SvKind((const uint8_t*)buf, size) == N3SV_SYSTEM && InterlockedExchange(&g_rn_sysAfter, 0)) RnSysSeen(dir, name, buf, size, "after the run");
}
static uint8_t RnHoldIt(uint32_t* err) { InterlockedIncrement(&g_rn_skip); InterlockedExchange(&g_rn_roll, 0); if (err) *err = 0; return 1; }
static uint8_t RnWriteBack(void* dir, void* name, void* buf, uint32_t size, uint32_t* err);
static uint8_t RnSave(void* dir, void* name, void* buf, uint32_t size, uint32_t* err) {  // only while a run is on
    const int st = (int)g_rn_st; RnPath p; wchar_t nm[40] = L"", wd[300] = L"";
    const int shape = dir && name && RnStr(wd, (const wchar_t*)dir, 300) && RnStr(nm, (const wchar_t*)name, 40) && RnPathOf(wd, &p) && RnIsSaveSlot(p.name) && buf && N3SvKind((const uint8_t*)buf, size) == N3SV_USER;
    if (!g_rn_hold.on) {
        const int mine = st == RN_SAVE && g_rn_ask && shape;
        const uint64_t h = mine ? RnHash((const uint8_t*)buf, size) : 0;
        const uint8_t r = SwSave(&g_sw_w, o_sh_save, dir, name, buf, size, err);
        if (mine && r && (!err || !*err) && InterlockedExchange(&g_rn_ask, 0)) {  // from here on nothing more
            g_rn.path = p; wcscpy(g_rn.name, nm); g_rn.hash = h; g_rn.size = size;
            _snwprintf(g_rn.back, 309, L"%ls_backup", p.root); g_rn.back[309] = 0;
            InterlockedExchange(&g_rn_roll, (LONG)GetCurrentThreadId());
            InterlockedExchange(&g_rn_hold.on, 1);
            Log("RUN: saved into %ls (%u bytes); nothing more is written from here on", p.slot, size);
        }
        return r;
    }
    if (!shape && buf && N3SvKind((const uint8_t*)buf, size) == N3SV_SYSTEM && InterlockedIncrement(&g_rn_sysTold) <= 6) RnSysSeen(dir, name, buf, size, "held in the run");
    if (st == RN_SECOND && shape && !g_rn.haveSecond && !_wcsicmp(p.slot, g_rn.path.slot) && size == g_rn.size) {
        uint8_t* c = (uint8_t*)malloc(size);
        if (c) { memcpy(c, buf, size); g_rn.second = c; InterlockedExchange(&g_rn.haveSecond, 1); }
        return RnHoldIt(err);
    }
    if (shape && InterlockedExchange(&g_rn_cap, 0)) RnDump(g_rn_capName, (const uint8_t*)buf, size, 0);
    if ((st != RN_LOAD && st != RN_CHECK) || !shape) return RnHoldIt(err);
    AcquireSRWLockExclusive(&g_rn_smx);
    uint8_t r = 1; int res = 2;
    if (g_rn_hold.on && (g_rn_st == RN_LOAD || g_rn_st == RN_CHECK)) {
        const int other = _wcsicmp(p.slot, g_rn.path.slot) || _wcsicmp(nm, g_rn.name);
        if (other && g_ol_way == OL_USED) Log("RUN: the game loaded another save slot (%ls) than the run's", p.slot);  // nobody chose one there: not the same
        else if (other) {  // another character of his: compared with that one's own file, which nobody touched either
            wchar_t f[360]; uint32_t n = 0; uint8_t* own = RnJoin(f, 360, p.slot, nm) ? RnReadFile(f, &n) : 0;
            Log("RUN: another save slot was loaded (%ls)", p.slot);
            g_rn.path = p; wcscpy(g_rn.name, nm); g_rn.hash = own ? RnHash(own, n) : 0; g_rn.size = n; free(own);
        }
        if (!other || g_ol_way != OL_USED) res = RnCompare((const uint8_t*)buf, size);
        if (res == 1) r = RnWriteBack(dir, name, buf, size, err); else r = RnHoldIt(err);
    } else r = RnHoldIt(err);
    ReleaseSRWLockExclusive(&g_rn_smx);
    InterlockedExchange(&g_rn_res, res == 1 && g_rn_hold.on ? 0 : res); InterlockedExchange(&g_ol_cmp, res == 1 && g_rn_hold.on ? 2 : res);
    return r;
}
static uint8_t RnWriteBack(void* dir, void* name, void* buf, uint32_t size, uint32_t* err) {  // it is him: this save goes through and the hold is over
    uint32_t e = 0;
    if (!RnMarkPut(RnHash((const uint8_t*)buf, size))) { Log("RUN: the marker cannot be written: held, asked again"); return RnHoldIt(err); }  // first, so that a power cut here does not look like a changed save
    InterlockedExchange(&g_rn_files.on, 0);
    const uint8_t r = SwSave(&g_sw_w, o_sh_save, dir, name, buf, size, &e);
    if (err) *err = e;
    if (!r || e) { InterlockedExchange(&g_rn_files.on, 1); Log("RUN: the first save did not reach the disk (%u): held, asked again", e); return r; }
    g_rn.tDone = GetTickCount(); g_rn.doneMark = 1; g_sh_last = 0;
    InterlockedExchange(&g_rn_hold.on, 0);
    return r;
}
// the two backups the game writes when it loads a save: it deletes the old one first. With the file calls held that one stays, so nothing is written either
static int RnBakHeld(void) { return g_rn_files.on; }
static int RnRollHeld(void) { return g_rn_hold.on && (DWORD)g_rn_roll != GetCurrentThreadId(); }  // the first save's own rolling backup is still his

// ---- the start
static void RnReset(void) { RmForget(); g_ol_way = g_ol_failed = 0; free(g_rn.second); g_rn.second = 0; g_rn.haveSecond = 0; g_rn.masks = 0; g_rn.how = N3RUN_OTHER; memset(&g_rn.sw, 0, sizeof g_rn.sw); memset(&g_rn.title, 0, sizeof g_rn.title); g_rn.tries = g_rn.asks = g_rn.titles = g_rn.doneMark = g_rn.placed = g_rn.again = 0; memset(&g_rn.top, 0, sizeof g_rn.top); g_rn.tTold = g_rn.tOut = g_rn.tSeen = g_rn.tLook = 0; }
static void RnAbort(const char* why) {  // the character was not touched yet: everything is the player's again at once
    if (!InterlockedExchange(&g_rn_ask, 0) && g_rn_st == RN_SAVE) for (int i = 0; i < 200 && !g_rn_hold.on; ++i) Sleep(5);  // the save thread is just beginning the hold: first let it
    InterlockedExchange(&g_rn_files.on, 0); InterlockedExchange(&g_rn_hold.on, 0); InterlockedExchange(&g_rn_roll, 0);
    if (g_rn.copy[0]) RnMarkGone();
    RnWhy(why); RnReset(); RnSet(RN_OFF);
    Log("RUN: not started: %s", why); TpRefuse(why); SgNote("The run did not start: %s.", why);
}
static void RnPause(const char* stage) { Log("RUN: stage: %s", stage); if (g_rn.stageMs) Sleep(g_rn.stageMs); }  // [RunHold] TestStageMs: time for test T5 to end the game here
static const char* RnCopy(void) {  // the copy thread. 0 = done
    wchar_t file[360], copies[330], own[420], rel[60]; uint32_t n = 0; uint64_t total = 0; ULARGE_INTEGER room; SYSTEMTIME t; const char* no = 0;
    if (!RnHome(g_rn.home, 300) || RnUnder(g_rn.home, g_rn.path.root) || !RnMakeDir(g_rn.home)) return "no folder for the copy of your save";
    if (!RnJoin(file, 360, g_rn.path.slot, g_rn.name)) return "the save's folder name is too long";
    RnPause("read back");
    uint8_t *a = RnReadFile(file, &n), *b = g_rn.second;
    if (!a || n != g_rn.size || RnHash(a, n) != g_rn.hash) no = "the save on the disk is not the one just written";
    else if (N3SvOpen(a, n) != N3SV_USER || !N3SvWhole(a, n) || N3SvOpen(b, n) != N3SV_USER || !N3SvWhole(b, n) || RnCount(a) < 1) no = "this game version's save cannot be read";
    else if ((g_rn.masks = RnLearn(a, b, g_rn.mask)) < 0) no = "the save changes too much by itself, try again while nothing happens";
    free(a); free(g_rn.second); g_rn.second = 0;
    if (no) return no;
    for (int i = 0; i < g_rn.masks; ++i) Log("RUN: changes by itself: record %u (%08X) byte %u, %u long", g_rn.mask[i].rec, g_rn.mask[i].hash, g_rn.mask[i].off, g_rn.mask[i].len);
    if (!RnWalk(g_rn.path.account, L"", RnAddSize, &total, 0)) return "the save folder cannot be read";
    if (!GetDiskFreeSpaceExW(g_rn.home, &room, 0, 0) || room.QuadPart < total + 64u * 1048576u) return "not enough free disk space for a copy of your saves";
    if (!RnJoin(copies, 330, g_rn.home, L"copies") || !RnMakeDir(copies)) return "the copy of your save cannot be made";
    GetLocalTime(&t); _snwprintf(rel, 59, L"run-%04u%02u%02u-%02u%02u%02u-%03u", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds); rel[59] = 0;
    if (!RnJoin(own, 420, copies, rel) || !CreateDirectoryW(own, 0)) return "the copy of your save cannot be made";
    RnPause("copy");
    if (!RnWalk(g_rn.path.account, L"", RnCopyOne, own, 0)) return "the copy of your save cannot be made";
    wcscpy(g_rn.copy, own); RnPrune(copies);
    RnPause("marker");
    if (!RnMarkPut(0)) return "the run cannot be written down";
    OlPrepare();
    Log("RUN: %llu bytes of saves are copied to %ls, %d piece(s) change by themselves", (unsigned long long)total, own, g_rn.masks);
    RnPause("copied");
    return 0;
}
static DWORD WINAPI RnCopyThread(LPVOID p) {
    const char* no;
    __try { no = RnCopy(); } __except (EXCEPTION_EXECUTE_HANDLER) { no = "the copy of your save raised an exception"; }
    if (no) snprintf(g_rn.jobWhy, sizeof g_rn.jobWhy, "%s", no);
    InterlockedExchange(&g_rn_job, no ? 3 : 2);
    return (void)p, 0;
}
static int RnBeginAs(const char* owner, const N3ScrollArenaReq* r, int how) {  // the service's run_begin_as. Any thread. 1 = on its way
    char why[160] = ""; const char* w = 0; const uint8_t* const st = GameState();
    if (!owner || !*owner || !r || r->size < sizeof *r || !r->mission || r->record < 0) w = "run_begin: bad request";
    else if (how != N3RUN_OTHER && how != N3RUN_OWN_GEAR) w = "run_begin: unknown kind of run";  // never a guess: the wrong one would put his gear away
    else if (N3ScrollDlcBlock(r->record)) w = N3BlockWhy(N3_BLOCK_NOT_OWNED);
    else if (OlHoming()) w = "your character is just being brought back";
    else if (RnOn()) w = g_rn_st == RN_STUCK ? "close and start the game again first" : "a run is on already";
    else if (InterlockedCompareExchange(&g_rn_job, 0, 0) == 1) w = "the last run is still ending, try again in a moment";
    else if ((w = SgHolds()) != 0) {}
    else if (SgMatchHeld()) w = SG_MATCH;
    else if (g_sv != SV_OFF) w = "another mode is still on";
    else if (Session(N3TRIPS_SESSION_ACTIVE)) w = "a fight is running";
    else if ((w = SgOnline()) != 0) {}
    else if (!(st && (st[3] || st[4]) && !st[2]) && !TpCanStart(0, why, sizeof why)) w = why;  // a menu that holds the game is waited for
    else if (SgInScroll(0) != 0) w = "you are in a Picture Scroll";
    else if (g_gd_net.due || GdReserved() != 0) w = "the game holds some of your items right now (a lesson or a dojo)";
    else if (!RnGuards(why, sizeof why)) w = why;
    if (w) { RnWhy(w); TpRefuse(w); return 0; }
    AcquireSRWLockExclusive(&g_rn_mx);
    const int mine = !RnOn();
    if (mine) {
        char ini[MAX_PATH]; TpIniPath(ini); RnReset(); g_rn.how = how; g_rn.stageMs = GetPrivateProfileIntA("RunHold", "TestStageMs", 0, ini); if (g_rn.stageMs > 60000u) g_rn.stageMs = 60000u;
        g_rn.why[0] = 0; g_rn.copy[0] = 0; snprintf(g_rn.owner, sizeof g_rn.owner, "%.24s", owner); g_rn.arena = *r; snprintf(g_rn.arenaName, sizeof g_rn.arenaName, "%s", r->name ? r->name : "Picture Scroll"); g_rn.arena.name = g_rn.arenaName;
        g_rn.t0 = GetTickCount(); SwBegin(&g_rn.sw);
        g_rn_sysTold = g_rn_sysAfter = 0; g_rn_res = g_rn_roll = g_rn_skip = g_rn_denied = g_rn_trophies = g_rn_job = g_rn_over = 0; g_rn_ask = 1;
        InterlockedExchange(&g_rn_st, RN_SAVE);
    }
    ReleaseSRWLockExclusive(&g_rn_mx);
    if (!mine) return 0;
    SgWatchStart();
    Log("RUN: %s asks for a run%s in mission 0x%X record %d; the game saves first", owner, how == N3RUN_OWN_GEAR ? " with the player's own gear" : "", r->mission, r->record);
    return 1;
}
static int RnBegin(const char* owner, const N3ScrollArenaReq* r) { return RnBeginAs(owner, r, N3RUN_OTHER); }
static int RnMayTouch(void) { return g_rn_hold.on && g_rn_files.on && !RnBroken(); }  // once more, directly before anything of him changes
static __attribute__((noinline)) int RnStash(void) {  // the game's own stash, mode 3: his items and gear are put away, nothing of the run's is in it
    uint64_t g = 0;
    if (!RnMayTouch() || !Rd64(g_rn_stashG, &g) || !g) return 0;
    __try { ((void (*)(uint64_t, uint32_t))g_rn_stashF)(g, 3); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("RUN: the stash raised an exception"); return 0; }
    return GdReserved() == 1;
}
static __attribute__((noinline)) void RnTitleAsk(void) {  // where trips_own_load.h may, the load of his save comes instead of the title at the end of it
    uint64_t g = 0; ++g_rn.titles; g_rn.tOut = GetTickCount() | 1u;
    if (!Rd64(g_rn_titleG, &g) || !g) { Log("RUN: the title cannot be asked for"); return; }
    __try { ((void (*)(uint64_t))g_rn_titleF)(g); Log("RUN: the title screen is asked for (%d)", g_rn.titles); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("RUN: the way to the title raised an exception"); }
}
static void RnLeaveBy(const char* why, int own) {  // game thread: the way out of a run that touched the character. own: without the title screen, if it can
    RnWhy(why); Log("RUN: over: %s; %ld save(s), %ld file call(s) and %ld achievement(s) were held", why, g_rn_skip, g_rn_denied, g_rn_trophies);
    memset(&g_rn.title, 0, sizeof g_rn.title); g_rn.titles = 0;
    own = own && g_ol_ready && g_rn_hold.on && g_rn_files.on && !SgOnlineNow() && !RnBroken();
    g_ol_failed = 0; InterlockedExchange(&g_ol_way, own ? OL_ASKED : OL_OFF); RnSet(RN_TITLE); RnTitleAsk();
}
static void RnLeave(const char* why) { RnLeaveBy(why, 0); }  // something is wrong here: the title, straight away
static int RnEnd(const char* owner, const char* why) {  // the service's run_end, and every other exit. Any thread
    const int st = (int)g_rn_st;
    if (st == RN_OFF || st > RN_IN) return 0;
    if (owner && strcmp(owner, g_rn.owner)) return 0;
    RnWhy(why && *why ? why : "the run is over");
    InterlockedExchange(&g_rn_over, 1);
    return 1;
}

// ---- the game's tick
static void RnTickSave(void) {
    if (g_rn_hold.on) {
        const SwIn i = SwRead(&g_sw_w, GetTickCount());
        if (!g_rn.placed) { g_rn.placed = 1; OlPlace(); }
        if (i.busy || i.now - i.tLast < SW_QUIET_MS) return;
        InterlockedExchange(&g_rn_roll, 0); InterlockedExchange(&g_rn_files.on, 1);  // his save and its backups are on the disk: now the files too
        g_rn.asks = 0; g_rn.tAsk = 0; RnSet(RN_SECOND); return;
    }
    const int r = SwRun(&g_rn.sw);
    if (r == SW_FAILED) RnAbort("the game could not save your progress first");
    else if (r == SW_DONE) { if (++g_rn.tries >= 3) RnAbort("the game saved, but not your character"); else SwBegin(&g_rn.sw); }  // that one was the system's
}
static void RnAsk(void) { ++g_rn.asks; g_rn.tAsk = GetTickCount() | 1u; __try { ((void (*)(void))GrFn(0x5B635C))(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("RUN: the game's autosave raised an exception"); } }
static void RnTickSecond(void) {
    if (g_rn.haveSecond) {
        g_rn_job = 1; g_rn.jobWhy[0] = 0; RnSet(RN_COPY);
        HANDLE h = CreateThread(0, 0, RnCopyThread, 0, 0, 0);
        if (h) CloseHandle(h); else { g_rn_job = 3; snprintf(g_rn.jobWhy, sizeof g_rn.jobWhy, "no thread for the copy"); }
        return;
    }
    if (g_rn.tAsk && GetTickCount() - g_rn.tAsk < 5000u) return;
    if (g_rn.asks >= 4) { RnAbort("the game does not save right now, try again"); return; }
    RnAsk();
}
static int TpScrollArena(const N3ScrollArenaReq* r);
static void RnTickCopy(void) {
    if (g_rn_job == 1) return;
    if (g_rn_job == 3) { RnAbort(g_rn.jobWhy); return; }
    char w[160] = ""; const char* b = RnBroken();
    if (!b && !g_ol_proof && OlInMission(0)) b = "a run from inside a mission is not possible on this game version";  // his way back could not be proven there (OlProve)
    if (b) { RnAbort(b); return; }
    InterlockedExchange(&g_rn_go, (LONG)GetCurrentThreadId()); const int ok = TpScrollArena(&g_rn.arena); InterlockedExchange(&g_rn_go, 0);
    if (!ok) { TpLastRefusal(w, sizeof w); RnAbort(w); return; }
    g_rn.t0 = GetTickCount(); RnSet(RN_TRAVEL);
}
static void RnTickTravel(int loading, int player) {
    if (g_sa_st == SA_OFF) { char w[160] = ""; TpLastRefusal(w, sizeof w); RnAbort(w[0] ? w : "the arena did not open"); return; }  // it never began, and its request is gone from the game
    if (g_sa_st != SA_IN || loading || !player || SgInScroll(0) != 1 || StageState() != 5) return;
    if (g_rn_over) return;
    if (GdReserved() != 0) { RnLeave("the game holds items already"); return; }
    const int own = g_rn.how == N3RUN_OWN_GEAR, ok = own ? RnMayTouch() : RnStash();
    RnSet(RN_IN);  // also when it failed: what it did is not known, so the title it is
    if (!ok) { RnLeave(own ? "your character cannot be protected any more" : "your items could not be put away"); return; }
    g_rn.tSeen = GetTickCount(); Log(own ? "RUN: the player keeps his own items; the run may begin" : "RUN: the player's items are put away; the run may begin");
}
static void RnTickIn(int loading, int player) {
    const char* b = 0; const uint32_t now = GetTickCount();
    if (now - g_rn.tLook >= 1000u) { g_rn.tLook = now; b = RnBroken(); const int own = g_rn.how == N3RUN_OWN_GEAR; if (!b && GdReserved() == own && !loading && player) b = own ? "the game put your items away" : "the game gave the items back"; }
    if (!b && SgOnlineNow()) b = "you are online now";
    if (!b && !loading && player && (g_sa_st != SA_IN || (SgInScroll(0) == 0 && !RmAway()) || SgLive() == SL_OTHER)) b = "the arena was left";
    if (b) RnLeave(b);
}
static void RnStuck(const char* why);
static void RnTickTitle(int loading, int player) {
    if (!player || loading || GetTickCount() - g_rn.tOut < 10000u) return;  // he still stands there: asked again
    if (g_rn.titles >= 6) RnStuck("the title screen does not come"); else RnTitleAsk();
}
enum { RN_TELL_MS = 300000 };  // one message; again only so that nobody plays on for hours unsaved
static void RnStuck(const char* why) {
    RnSet(RN_STUCK); RnWhy(why); g_rn.tTold = 0; g_rn.tOut = 0;
    Log("RUN: %s. Nothing is saved any more until the game is started again; the save on the disk is the one from before the run", why);
}
static int RnAgain(const char* why) {  // his save from before the run may be loaded once more, without the title screen. Once in a run
    if (g_rn.again || !g_ol_ready || !g_rn_hold.on || !g_rn_files.on || SgOnlineNow() || RnBroken()) return 0;
    g_rn.again = 1; Log("RUN: %s. Nothing was saved; the save from before the run is loaded once more", why);
    return 1;
}
static void RnNoWay(const char* why) { g_rn.again = 1; OlBack(why); RnTitleAsk(); }  // the load without the title did not end in a world, or cannot be asked for again: the title, once
static void RnNotHim(const char* why) {
    if (!RnAgain(why)) { if (g_ol_way == OL_USED && !g_rn.again) RnNoWay(why); else RnStuck(why); return; }
    memset(&g_rn.title, 0, sizeof g_rn.title); g_rn.titles = 0; g_ol_failed = 0;
    InterlockedExchange(&g_ol_way, OL_ASKED); RnSet(RN_TITLE); if (g_olc.on) OlCover(1, "once more"); RnTitleAsk();
}
static void RnTops(void) {  // the game's thread, he stands in the world
    ItBag b; ItLine l[N3IT_ROWS]; RnFree f; memset(&f, 0, sizeof f);
    const int n = g_it_can == 1 && ItBagRead(&b) ? ItLines(&b, l, N3IT_ROWS) : 0;
    for (int i = 0; i < n && f.n < RN_FREE; ++i) { f.r[f.n].id = l[i].id; f.r[f.n++].base = l[i].base; }
    AcquireSRWLockExclusive(&g_rn_smx); g_rn.top = f; ReleaseSRWLockExclusive(&g_rn_smx);
}
static void RnTickCheck(int loading, int paused, int player) {
    const LONG res = InterlockedExchange(&g_rn_res, 0); const uint32_t now = GetTickCount();
    if (res == 3) { RnNotHim("this character has no save to compare with"); return; }
    if (res == 2 && g_rn_st == RN_CHECK && ++g_rn.tries >= 3) { RnNotHim("the character that was loaded is not the one in the save"); return; }
    if (g_ol_way == OL_USED && !player && now - g_rn.tOut > OL_WORLD_MS) { RnNoWay("the world did not come"); return; }
    if (loading || paused || !player) { g_rn.tSeen = 0; return; }
    if (!g_rn.tSeen) { g_rn.tSeen = now | 1u; return; }
    if (now - g_rn.tSeen < 2000u) return;
    if (g_rn_st == RN_LOAD) { RnTops(); RnSet(RN_CHECK); g_rn.asks = 0; g_rn.tries = 0; g_rn.tAsk = 0; }
    if (g_rn.tAsk && now - g_rn.tAsk < 5000u) return;
    if (g_rn.asks >= 12) { RnNotHim("the game did not save after the run"); return; }
    RnAsk();
}
static void RnDone(void) {  // the compared save is written. The marker goes last
    if (g_rn.stageMs && GetTickCount() - g_rn.tDone < g_rn.stageMs) return;
    if (g_ol_way == OL_USED) { g_olh.t0 = GetTickCount(); InterlockedExchange(&g_ol_home, 1); }  // before OFF: until he stands in his place he is still coming back
    InterlockedExchange(&g_rn_sysAfter, 1); RnMarkGone(); RnReset(); RnSet(RN_OFF);
    memset(&g_gd_net, 0, sizeof g_gd_net); g_gd_net.atStart = -1;
    Log("RUN: the player's own character is back and saved; everything is as before"); SgNote("Your own character is back.");
}
static void RnTickIn1(void) {
    uint8_t st[5] = {0}; const uint8_t* gs = GameState(); const int gm = gs && SgCopy(st, gs, sizeof st);
    const int loading = !gm || st[2], paused = st[3] || st[4], player = PlayerChar() != 0, s = (int)g_rn_st;
    if ((s == RN_LOAD || s == RN_CHECK) && !g_rn_hold.on) { if (player && !loading) RnDone(); return; }  // proven before the world was there (OlProve): it is waited for
    if (g_rn_over && s <= RN_IN) {
        char w[160]; AcquireSRWLockExclusive(&g_rn_mx); snprintf(w, sizeof w, "%s", g_rn.why); ReleaseSRWLockExclusive(&g_rn_mx);
        if (s == RN_COPY && g_rn_job == 1) return;  // the copy thread first
        if (s < RN_TRAVEL) { InterlockedExchange(&g_rn_over, 0); RnAbort(w); return; }
        if (loading || !player) return;             // on his way in: as soon as he stands
        InterlockedExchange(&g_rn_over, 0); RnLeaveBy(w, 1); return;
    }
    if (player && !loading && !paused && InterlockedExchange(&g_rn_capAsk, 0)) RnAsk();
    switch (s) {
    case RN_SAVE: case RN_SECOND: case RN_COPY:
        if (loading || !player) { if (s == RN_COPY && g_rn_job == 1) return; RnAbort("a load came before the run, try again"); return; }
        if (paused) { if (GetTickCount() - g_rn.t0 > 120000u && g_rn_job != 1) RnAbort("the game stayed paused"); return; }
        if (s == RN_SAVE) RnTickSave(); else if (s == RN_SECOND) RnTickSecond(); else RnTickCopy();
        break;
    case RN_TRAVEL: RnTickTravel(loading, player); break;
    case RN_IN: RnTickIn(loading, player); break;
    case RN_TITLE: RnTickTitle(loading, player); break;
    case RN_LOAD: case RN_CHECK: RnTickCheck(loading, paused, player); break;
    // RN_STUCK: he is left where he is and told (RnWatch). Sending him to the title again and again helped nobody (12-26)
    default: break;
    }
}
static void RnTick(void) {
    if (!RnOn()) return;
    __try { RnTickIn1(); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("RUN: tick exception %08lX in state %s", GetExceptionCode(), RnName((int)g_rn_st)); }  // the hold stays: it is not the tick's to lift
}
// the watch thread, four times a second: the title is where the game may not tick
static void RnWatch(void) {
    static SRWLOCK mx = SRWLOCK_INIT; const LONG s = g_rn_st;
    if (s > RN_TRAVEL && s <= RN_TITLE && g_ol_way != OL_LOADING && TryAcquireSRWLockExclusive(&mx)) {
        uint8_t st[5] = {0}; const uint8_t* gs = GameState(); const int gm = gs && SgCopy(st, gs, sizeof st);
        if (StStep(&g_rn.title, GetTickCount(), PlayerChar() != 0, gm && st[2], gm, s == RN_TITLE) && (g_rn_st == RN_IN || g_rn_st == RN_TITLE)) {
            g_rn.tSeen = 0; g_rn.tries = g_rn.asks = 0; InterlockedExchange(&g_rn_res, 0); InterlockedExchange(&g_rn_over, 0); RnSet(RN_LOAD);
            RnTell(g_ol_failed ? "Your character could not be loaded without the title screen this time. Choose Continue: nothing is lost." : "The run is over. Choose Continue: your own character is loaded.");
            InterlockedExchange(&g_ol_way, OL_OFF);
        }
        ReleaseSRWLockExclusive(&mx);
    }
    if (s == RN_STUCK && (!g_rn.tTold || GetTickCount() - g_rn.tTold > RN_TELL_MS)) { g_rn.tTold = GetTickCount() | 1u; RnTell("Your character could not be loaded. Close and start the game again: your save is untouched, but nothing is saved until then."); }
    char t[200]; AcquireSRWLockExclusive(&g_rn_mx); memcpy(t, g_rn.tell, sizeof t); ReleaseSRWLockExclusive(&g_rn_mx);
    if (!t[0]) return;
    const N3OverlayApi* o = (const N3OverlayApi*)N3ToolGet(N3_OVERLAY_SVC, 1, NULL);
    if (!o || !o->note || !o->note(t)) return;
    AcquireSRWLockExclusive(&g_rn_mx); if (!strcmp(t, g_rn.tell)) g_rn.tell[0] = 0; ReleaseSRWLockExclusive(&g_rn_mx);
}

// ---- the next start of the game: was a run cut off? Its save must be the one from before. Never puts anything back by itself
static int RnLookBack(void) {  // RN_M_*, -1 = no marker
    wchar_t p[420], f[900], q[420]; uint32_t n = 0; static RnMark m;
    if (!RnHome(g_rn.home, 300) || !RnMarkPath(p, 420)) return -1;
    uint8_t* t = RnReadFile(p, &n);
    if (!t) return -1;
    const int ok = RnMarkRead((const char*)t, &m); free(t);
    if (!ok) { Log("RUN: a torn marker is removed (its run never began)"); DeleteFileW(p); return -1; }
    uint8_t* s = MultiByteToWideChar(CP_UTF8, 0, m.file, -1, f, 900) ? RnReadFile(f, &n) : 0;
    const int j = RnMarkJudge(&m, s != 0, s ? RnHash(s, n) : 0, n); free(s);
    if (j == RN_M_CLEAN) { DeleteFileW(p); Log("RUN: the game was closed during a run; the save is the one from before it"); return j; }
    if (RnJoin(q, 420, g_rn.home, L"run.marker.last")) MoveFileExW(p, q, MOVEFILE_REPLACE_EXISTING);
    Log("RUN: the game was closed during a run, and %s is %s since. Steam Cloud or another device can do that. The copy from before the run: %s", m.file, j == RN_M_GONE ? "gone" : "another one", m.copy);
    RnTell(j == RN_M_GONE ? "A run was cut off and your save file is gone. Its copy: %LOCALAPPDATA%\\Nioh3RunHold\\copies" : "Your save changed since the last run was cut off (Steam Cloud or another device?). A copy: %LOCALAPPDATA%\\Nioh3RunHold\\copies");
    SgWatchStart();
    return j;
}

// ---- the service's other calls
static int RnGear(void) {  // trips_keepgear.h: may somebody change what the player wears?
    return g_rn_st == RN_OFF ? KG_RUN_NONE : g_rn_st == RN_IN && g_rn.how == N3RUN_OWN_GEAR ? KG_RUN_OWN : KG_RUN_HOLD;
}
static int RnState(char* why, int n) {
    if (why && n > 0) { AcquireSRWLockExclusive(&g_rn_mx); snprintf(why, (size_t)n, "%s", g_rn.why); ReleaseSRWLockExclusive(&g_rn_mx); }
    switch (g_rn_st) {
    case RN_OFF: return OlHoming() ? N3RUN_LEAVING : N3RUN_NONE;
    case RN_SAVE: case RN_SECOND: case RN_COPY: return N3RUN_SAVING;
    case RN_TRAVEL: return N3RUN_COMING;
    case RN_IN: return g_rn_over ? N3RUN_LEAVING : N3RUN_IN;
    case RN_STUCK: return N3RUN_BROKEN;
    default: return N3RUN_LEAVING;
    }
}
static int RnCapture(const char* name) {
    if (!name || !*name || strlen(name) >= sizeof g_rn_capName || !g_rn_hold.on || !g_rn_files.on || g_rn_st < RN_COPY || g_rn_st == RN_TITLE || g_rn_st == RN_LOAD) return 0;
    for (const char* c = name; *c; ++c) if (!(*c >= 'a' && *c <= 'z') && !(*c >= 'A' && *c <= 'Z') && !(*c >= '0' && *c <= '9') && *c != '-' && *c != '_') return 0;
    strcpy(g_rn_capName, name); InterlockedExchange(&g_rn_cap, 1); InterlockedExchange(&g_rn_capAsk, 1);
    return 1;
}
static int RnReady(const char* owner) { return !(owner && g_rn_st == RN_IN && !g_rn_over && g_rn_hold.on && g_rn_files.on && !strcmp(owner, g_rn.owner)) ? 0 : g_rn.how == N3RUN_OWN_GEAR ? 2 : 1; }
// ---- tests in the game before the mode exists: Nioh3Trips.ini [RunHold] Test=1 (never shipped so), then one line in <our folder>\test.cmd:
// begin <mission hex> <record> | end | capture <name> | state | arenas (the places of this world, in the log) |
// swap <row id | mission hex | back> <off | wait | ms to load ahead> (trips_ahead.h, result in the log: SWAP). The answer is in test.out.
static volatile LONG g_rn_test;
static void RnTestPoll(void) {  // the watch thread
    static uint32_t last; static LONG shown = -1; wchar_t p[420]; uint32_t n = 0; char out[320], why[160], a[40] = "", rest[40] = ""; unsigned m = 0; int rec = 0, r = -1;
    if (!g_rn_test || GetTickCount() - last < 500u || !g_rn.home[0]) return;
    last = GetTickCount();
    uint8_t* t = RnJoin(p, 420, g_rn.home, L"test.cmd") ? RnReadFile(p, &n) : 0;
    if (t) {
        DeleteFileW(p);
        if (sscanf((const char*)t, "%39s %39s", a, rest) < 1) a[0] = 0;
        if (!strcmp(a, "begin") && sscanf((const char*)t, "%*s %x %d", &m, &rec) == 2) { N3ScrollArenaReq q; memset(&q, 0, sizeof q); q.size = sizeof q; q.mission = m; q.record = rec; q.name = "Test run"; r = RnBegin("RunTest", &q); }
        else if (!strcmp(a, "end")) r = RnEnd("RunTest", "ended by the test");
        else if (!strcmp(a, "capture")) r = RnCapture(rest);
        else if (!strcmp(a, "state")) r = 1;
        else if (!strcmp(a, "arenas")) r = PwList();
        else if (!strcmp(a, "swap")) { if (!g_pw_ask && AhParse((const char*)t, g_pw_req.id, &g_pw_req.early)) { InterlockedExchange(&g_pw_ask, 1); r = 1; } }
        free(t);
    } else if (shown == g_rn_st) return;
    shown = g_rn_st;
    const int st = RnState(why, sizeof why);
    n = (uint32_t)snprintf(out, sizeof out, "%s=%d state=%d %s ready=%d held=%ld files=%ld skipped=%ld denied=%ld why=%s\n", a[0] ? a : "-", r, st, RnName((int)g_rn_st), RnReady("RunTest"), (long)g_rn_hold.on, (long)g_rn_files.on, (long)g_rn_skip, (long)g_rn_denied, why);
    if (n < sizeof out && RnJoin(p, 420, g_rn.home, L"test.out")) RnWriteFile(p, out, n);
    Log("RUN: test: %s", out);
}
static void RnTestStart(void) {
    char ini[MAX_PATH]; TpIniPath(ini);
    if (GetPrivateProfileIntA("RunHold", "Test", 0, ini) != 1 || !RnHome(g_rn.home, 300) || !RnMakeDir(g_rn.home)) return;
    g_rn_test = 1; Log("RUN: test commands are on"); AhHook(); SgWatchStart();
}
static const char* RnHolds(void) { return OlHoming() ? "your character is just being brought back" : !RnOn() || (DWORD)g_rn_go == GetCurrentThreadId() ? 0 : g_rn_st == RN_STUCK ? "close and start the game again first" : "a run is on, end it first"; }  // why nothing else starts
