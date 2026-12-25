// addr_ahead.h - looks up the game addresses of a mod on its own thread at start, so that no game thread does it later. C and C++.
// Why: the table of common/gamerva.h is for game v2.02. On any other version the first Grva(x) of each address searches the whole game
// code (60 MB) on the thread that asks: 51 ms on average, up to 139 ms (3.00.02 code, docs/stutter-ideas.md). A mod that calls GrVerify
// at start has them all already; the mods that do not froze the game for 160 to 340 ms the first time a feature was used.
// What: GrAheadStart, from Nioh3Mod_Init. A low priority thread waits for the unpacked code and searches it once for all entries. The
// first DLL of the process does the wait and the search, the others with the same table copy its result (named memory of this process).
// Same results: a hit is what Grva would have found. Once the code is unpacked a miss is final, as after GrVerify: every later Grva is a
// table read. Until then the mod's ticks wait: add them with GrTickAdd (gamerva.h) or MtStart (mod_tick.h), and start a callback that
// another tool calls on the game thread with GrAheadBusy().
// [Speed] AddressesAhead in the mod's own ini (support only, no ini or menu lists it): 0 = off, each address at its first use.
#pragma once
#include "gamerva.h"
#include "code_wait.h"
#include "own_ini.h"  // needs g_dir and N3_LOG_NAME (common/mod_base.h): the own ini has the log's name
#ifndef N3_ADDR_AHEAD_DEFAULT
#define N3_ADDR_AHEAD_DEFAULT 1
#endif

typedef struct { volatile LONG ready; LONG sample, whole; LONG at[GR_COUNT]; } GrAheadShare;  // another layout = another name below
static volatile LONG g_gr_ahead_shared;  // 1 = the result came from another DLL (tests, log)
static LONG g_gr_ahead_whole;            // 1 = all check spots of code_ready.h were seen before the search: what it missed is not there

static uint32_t GrAheadTableHash(uint32_t h, const GrDef* defs, int count) {
    for (int i = 0; i < count; ++i) {
        const GrDef* d = &defs[i];
        const uint32_t v[] = {d->rva, d->kind, (uint32_t)d->offset, d->dispOff, d->insnLen, (uint32_t)d->addend};
        for (size_t k = 0; k < sizeof v / sizeof *v; ++k) h = (h ^ v[k]) * 0x01000193u;
        for (const char* c = d->pattern; c && *c; ++c) h = (h ^ (uint8_t)*c) * 0x01000193u;
    }
    return h;
}
static uint32_t GrAheadTableId(void) {  // the entries this DLL was built with
    uint32_t h = GrAheadTableHash(0x811C9DC5u, k_grdefs, GR_COUNT);
#ifdef GR_OLDER_COUNT
    h = GrAheadTableHash(h, k_grolder, GR_OLDER_COUNT);
#endif
    return h;
}
// who: wait for the unpacked code first (its check spots), unless another DLL's result is there; null = search now.
// Searches (or copies) and publishes the hits. Returns how many entries are known now; -1 = nothing done (code still packed or changing).
static __attribute__((unused)) int GrAheadFill(const char* who) {
    static LONG at[GR_COUNT];  // one caller: the thread below
    char name[80];
    LONG id = 0;
    int n = 0;
    snprintf(name, sizeof name, "Local\\Nioh3Addr2-%lu-%08X-%d", GetCurrentProcessId(), GrAheadTableId(), (int)GR_COUNT);
    HANDLE map = CreateFileMappingA(INVALID_HANDLE_VALUE, 0, PAGE_READWRITE, 0, sizeof(GrAheadShare), name);
    GrAheadShare* sh = map ? (GrAheadShare*)MapViewOfFile(map, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(GrAheadShare)) : 0;
    strcat(name, "-m");
    HANDLE one = CreateMutexA(0, FALSE, name);
    if (one) WaitForSingleObject(one, 2 * N3CR_GIVE_UP_MS);  // another DLL is searching: its result is next
    if (sh && sh->ready) {
        const N3CodeSample s = GrSampleNow();
        if (!s.encrypted && (LONG)s.id == sh->sample) { memcpy(at, sh->at, sizeof at); id = sh->sample; g_gr_ahead_whole = sh->whole; InterlockedExchange(&g_gr_ahead_shared, 1); }
    }
    if (!id && who) g_gr_ahead_whole = !GrWaitCode(who);
    for (int tries = 0; !id && tries < 3; ++tries) {
        const N3CodeSample before = GrSampleNow();
        if (before.encrypted) break;
        memset(at, 0, sizeof at);
        InterlockedIncrement(&g_gr_scans);
        GrBatchInto(at);
        if (GrSampleNow().id == before.id) id = (LONG)before.id;  // else the code changed during the search: "exactly one match" is not proven
    }
    if (id && sh && !sh->ready) { memcpy(sh->at, at, sizeof at); sh->sample = id; sh->whole = g_gr_ahead_whole; InterlockedExchange(&sh->ready, 1); }
    if (one) { ReleaseMutex(one); CloseHandle(one); }
    if (sh) UnmapViewOfFile(sh);  // map stays open: the memory lives as long as the process, for the DLLs that come later
    if (!id) return -1;
    for (int i = 0; i < GR_COUNT; ++i) {
        if (at[i] > 1) InterlockedCompareExchange(&g_gr_cache[i], at[i], 0);
        else if (at[i] == 1 && !g_gr_cache[i]) g_gr_miss[i] = id;
        n += g_gr_cache[i] > 1;
    }
    return n;
}
// After GrAheadFill: what is not known now is final, and so are the few entries one search for all cannot do (imports, no pattern).
static void GrAheadSettle(void) {
    const LONG id = g_gr_sample_id;
    for (int i = 0; i < GR_COUNT; ++i)
        if (!g_gr_cache[i]) { const LONG c = id && g_gr_miss[i] == id ? 1 : (LONG)GrResolveOne(i) + 1; InterlockedCompareExchange(&g_gr_cache[i], c, 0); }
    InterlockedExchange(&g_gr_settled, 1);
}
static DWORD WINAPI GrAheadThread(LPVOID who) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    int n, tries = 0;
    const DWORD t0 = GetTickCount();
    while (GrSampleNow().encrypted) Sleep(N3CR_POLL_MS);  // microseconds a look; the wait for the check spots reads all of the code each time
    for (;;) {  // not all check spots seen: the code must stand still for a while before a miss counts
        n = GrAheadFill(tries++ ? 0 : (const char*)who);
        const LONG id = g_gr_sample_id;
        if (n >= 0 && g_gr_ahead_whole) break;
        Sleep(N3CS_STABLE_MS);
        const N3CodeSample s = GrSampleNow();
        if (n >= 0 && !s.encrypted && (LONG)s.id == id) break;
    }
    GrAheadSettle();
    if (g_gr_log) g_gr_log("addresses ahead: %d of %d known after %lu ms%s", n, (int)GR_COUNT, GetTickCount() - t0, g_gr_ahead_shared ? " (searched by another mod)" : "");
    InterlockedExchange(&g_gr_ahead_busy, 0);  // the mod's ticks start
    return 0;
}
// For a callback on the game thread that is no tick of ours (a feed of the Frames tool): 1 = come back later.
static inline __attribute__((unused)) int GrAheadBusy(void) { return g_gr_ahead_busy != 0; }
static __attribute__((unused)) int GrAheadOn(void) {
    char ini[MAX_PATH]; OwnIniPath((const void*)&GrAheadThread, N3_LOG_NAME ".ini", ini);
    return GetPrivateProfileIntA("Speed", "AddressesAhead", N3_ADDR_AHEAD_DEFAULT, ini) != 0;
}
// After GrInit, from Nioh3Mod_Init (the loader keeps the DLL from then on). who: a string constant.
static __attribute__((unused)) void GrAheadStart(const char* who) {
    if (g_gr_known || !GrAheadOn()) return;  // known game: every lookup is a table read
    InterlockedExchange(&g_gr_ahead_busy, 1);
    HANDLE t = CreateThread(0, 0, GrAheadThread, (LPVOID)who, 0, 0);
    if (t) CloseHandle(t); else InterlockedExchange(&g_gr_ahead_busy, 0);  // no thread: each address at its first use, as without this
}
