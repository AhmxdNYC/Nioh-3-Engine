// trips_script_room.h - room for the scripts of a whole region.
// Every object with a script (chests, doors, shrines, boxes, the missions) takes its script's memory from one memory of the game, 10 MB, fixed
// when the game starts. An arena in another world brings all objects of the region at once, about 700 scripts and 7 to 8 MB with the game version
// 3.01.01, and when the 10 MB are full the game goes on with the null it got: Nioh3.exe+496EFA / +498B7F, read of 20.
// So once that memory has no room, and only then, a request is answered from a second region (32 MB, taken at that moment). All the game's calls go
// through the memory's method table: this object gets a copy of it with four answers of ours (allocate, allocate on a border, free, "is it mine").
// Found by pattern and checked before anything is written; not as known = off, and the game is as it is without us.
// Never taken back: blocks of ours can live as long as the game does.
#pragma once
#include "trips_script_room_calc.h"
enum { SR_BYTES = 32 << 20, SR_VT_BEFORE = 1 };
typedef void* (*SrAllocFn)(void* self, size_t n, const void* tag);
typedef void* (*SrAlignedFn)(void* self, size_t n, size_t align, const void* tag);
typedef void (*SrFreeFn)(void* self, void* p);
typedef uint8_t (*SrOwnsFn)(void* self, const void* p);
static struct { SRWLOCK mx; SrRegion r; int tried; void* vt[SR_VT_BEFORE + SR_SLOTS]; SrAllocFn alloc; SrAlignedFn aligned; SrFreeFn free; SrOwnsFn owns; volatile LONG on, refused; uint64_t arena; } g_sr = {SRWLOCK_INIT};

static void* SrMore(size_t n, size_t align, const void* tag) {
    void* p = 0; int first = 0, ok = 1;
    AcquireSRWLockExclusive(&g_sr.mx);
    if (!g_sr.tried) {
        g_sr.tried = first = 1; void* m = VirtualAlloc(0, SR_BYTES, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        if (m) SrInit(&g_sr.r, m, SR_BYTES); else ok = 0;
    }
    if (g_sr.r.lo) p = SrAlloc(&g_sr.r, n, align, tag);
    ReleaseSRWLockExclusive(&g_sr.mx);
    if (first) Log(ok ? "SCRIPT ROOM: the game's script memory is full, its next requests go to a second region (%d MB)" : "SCRIPT ROOM: the game's script memory is full and Windows gives no %d MB", SR_BYTES >> 20);
    if (!p && ok && InterlockedIncrement(&g_sr.refused) == 1) Log("SCRIPT ROOM: no room for %llu bytes in the second region either", (unsigned long long)n);
    return p;
}
static int SrMine(const void* p) { return SrOwns(&g_sr.r, p); }  // lo / hi are set once, before the first block is given out
static void* h_sr_alloc(void* self, size_t n, const void* tag) { void* p = g_sr.alloc(self, n, tag); return p ? p : SrMore(n, 16, tag); }
static void* h_sr_aligned(void* self, size_t n, size_t align, const void* tag) {  // the game's own asks "allocate" for a small border: then p is ours already
    void* p = g_sr.aligned(self, n, align, tag); return p ? p : SrMore(n, align, tag);
}
static void h_sr_free(void* self, void* p) {
    if (!SrMine(p)) { g_sr.free(self, p); return; }
    AcquireSRWLockExclusive(&g_sr.mx); const int ok = SrFree(&g_sr.r, p); ReleaseSRWLockExclusive(&g_sr.mx);
    if (!ok) { static volatile LONG n; if (InterlockedIncrement(&n) <= 5) Log("SCRIPT ROOM: %p was freed and is no block in use", p); }
}
static uint8_t h_sr_owns(void* self, const void* p) { return SrMine(p) ? 1 : g_sr.owns(self, p); }

// arena: the inner memory. 0 = on, else why not
static const char* SrPut(uint64_t arena, uintptr_t imgLo, uintptr_t imgHi) {
    uint64_t vt = 0, v[12]; const uint8_t* f[SR_SLOTS] = {0}; static uint8_t code[SR_SLOTS][96];
    if (!GdCopy(v, (uintptr_t)arena, sizeof v)) return "it cannot be read";
    vt = v[0];
    if (vt < imgLo + 8 || vt + SR_SLOTS * 8 > imgHi) return "its methods are not the game's";
    // +10 all of it, +18 bytes before a block, +20 the memory, +28 first, +30 end, +50 most used, +58 used
    if (v[3] != SR_HEAD || !v[4] || v[5] < v[4] || v[6] <= v[5] || v[6] - v[5] != v[2] || v[11] > v[2] || v[10] < v[11] || v[10] > v[2]) return "its state is not as known";
    if (!GdCopy(g_sr.vt, (uintptr_t)vt - SR_VT_BEFORE * 8, sizeof g_sr.vt)) return "its methods cannot be read";
    void** const m = g_sr.vt + SR_VT_BEFORE;
    static const uint8_t need[] = {SR_ALLOC, SR_ALIGNED, SR_FREE, SR_SIZE, SR_TAG, SR_OWNS};
    for (int i = 0; i < (int)sizeof need; ++i) {
        const uintptr_t a = (uintptr_t)m[need[i]];
        if (a <= imgLo || a + 96 >= imgHi || !GdCopy(code[need[i]], a, 96)) return "its methods are not the game's";
        f[need[i]] = code[need[i]];
    }
    const char* no = SrMethods(f); if (no) return no;
    g_sr.alloc = (SrAllocFn)m[SR_ALLOC]; g_sr.aligned = (SrAlignedFn)m[SR_ALIGNED]; g_sr.free = (SrFreeFn)m[SR_FREE]; g_sr.owns = (SrOwnsFn)m[SR_OWNS];
    m[SR_ALLOC] = (void*)h_sr_alloc; m[SR_ALIGNED] = (void*)h_sr_aligned; m[SR_FREE] = (void*)h_sr_free; m[SR_OWNS] = (void*)h_sr_owns;
    HMODULE self; GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, (LPCWSTR)(void*)h_sr_alloc, &self);  // the table points here from now on
    MemoryBarrier();
    if (InterlockedCompareExchange64((volatile LONG64*)arena, (LONG64)(uintptr_t)m, (LONG64)vt) != (LONG64)vt) return "somebody else changed it";
    g_sr.arena = arena; InterlockedExchange(&g_sr.on, 1);
    Log("SCRIPT ROOM: ready behind the game's script memory (%llu KB, %llu KB in use)", (unsigned long long)(v[2] >> 10), (unsigned long long)(v[11] >> 10));
    return 0;
}
// from the table of memories to the inner one. 0 = on; *again: the game has not made it yet
static const char* SrInstallAt(uint32_t slot, uint32_t at, uintptr_t imgLo, uintptr_t imgHi, int* again) {
    uint64_t table = 0, outer = 0, vt = 0, fn = 0, inner = 0, arena = 0; uint8_t c[11]; uint32_t in; *again = 1;
    if (!Rd64(imgLo + slot, &table) || !table || !Rd64(table + at, &outer) || !outer || !Rd64(outer, &vt) || !vt) return "the game has not made it yet";
    if (vt <= imgLo || vt >= imgHi || !Rd64(vt + SR_ALLOC * 8, &fn) || fn <= imgLo || fn >= imgHi || !GdCopy(c, (uintptr_t)fn, sizeof c) || !(in = SrInnerAt(c))) { *again = 0; return "it hands its calls on another way"; }
    if (!Rd64(outer + in, &inner) || !inner || !Rd64(inner + 0x18, &arena) || !arena) return "the game has not made it yet";
    *again = 0;
    return SrPut(arena, imgLo, imgHi);
}
static DWORD WINAPI SrWorker(LPVOID p) {  // the game's code is packed at first, and the memory comes a little later
    const char* no = "not found"; int again = 1, bad = 0; uint32_t slot = 0, at = 0; (void)p;
    GrWaitCode("SCRIPT ROOM");
    for (int i = 0; i < 3000 && bad < 100; ++i, Sleep(slot ? 100 : 1000)) {  // bad: it is there and not as known; looked at again for 10 s, the game may be making it
        const uintptr_t hi = GdImageEnd();
        if (!slot && hi) {
            __try { for (int k = 0; k < g_gr_nexec && !slot; ++k) if (!SrFind((const uint8_t*)B, (const uint8_t*)hi, g_gr_exec[k].p, g_gr_exec[k].p + g_gr_exec[k].n, &slot, &at)) slot = 0; } __except (EXCEPTION_EXECUTE_HANDLER) { slot = 0; }
        }
        if (slot && !(no = SrInstallAt(slot, at, B, hi, &again))) return 0;
        if (slot && !again) ++bad;
        if (!slot && i > 120) break;
    }
    Log("SCRIPT ROOM: off, the game's script memory: %s", no);
    PSkip_Off("Trips", "room for the scripts of large regions (an arena in another world can crash the game)", "");
    return 0;
}
static void SrTick(void) {  // how much of it was needed, once more at every new high of a megabyte
    static uint64_t told; const uint64_t peak = g_sr.r.peak;
    if (peak < told + (1 << 20) && !(peak && !told)) return;
    told = peak; Log("SCRIPT ROOM: %llu KB of the second region used at most, %llu KB now (%u blocks)", (unsigned long long)(peak >> 10), (unsigned long long)(g_sr.r.used >> 10), g_sr.r.n);
}
