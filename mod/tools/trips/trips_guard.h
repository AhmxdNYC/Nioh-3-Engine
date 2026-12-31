// trips_guard.h - a trip into a sandbox mission (tutorial, dojo) keeps the player's own items and gear (site report #7).
// MOVED from Boss Rematch (keepgear.cpp / hooks.cpp InstallVeto): whoever starts the trip owns the protection, so every caller has it with
// any mod off. Those missions' scripts call Item::ReserveAllItem* (stash every item), Item::ClearEquipment, then give the mission's own kit.
// While a trip runs (KeepGearLevel() not 0) these script natives are skipped:
//   * strip natives (reserve / clear equipment): always during a trip; the first one marks the trip as a sandbox trip.
//   * kit natives: only once the trip is a sandbox trip, so a normal boss mission's own script rewards are untouched.
// Decided by what the mission script calls, no boss / mission lists. The natives are found by name in the game's script table, on any game
// version. A strip native that cannot be guarded = the gear-stripping arenas are refused (TpGearRefusal) and every other one still starts.
// Safety net (KeepGearTick): if the game's reserve flag went up during a trip anyway, the game's own restore (what Item::ResetReserveItem
// does) is run after the trip, so the stashed items come back. Never in a lesson: only once the player has stood outside every arena that
// takes gear for a few seconds; until then it is owed.
// Setting: Nioh3Trips.ini [Rematch] KeepGearInArenas (default 1; 0 = the game's own behaviour, the player's choice: nothing is refused).
#pragma once

#define GD_LIST(X) \
    X(0, "Item::ReserveAllItemAll", 1) X(1, "Item::ReserveAllItemDojo", 1) X(2, "Item::ReserveAllItemEdo", 1) X(3, "Item::ClearEquipment", 1) \
    X(4, "Item::AddEquipment", 0) X(5, "Item::AddEquipmentBySlot", 0) X(6, "Item::AddEquipmentPreset", 0) X(7, "Item::AddFixItem", 0) \
    X(8, "Item::AddItem", 0) X(9, "Item::AddItemNoNotice", 0) X(10, "Item::AddMagicItem", 0) X(11, "Item::SetShortCut", 0) \
    X(12, "Player::EquipNinjutsu", 0) X(13, "Player::AddSkill", 0) X(14, "Player::AddSkillDojo", 0) \
    /* the dojo flow switches damage off for every character while it waits for the duel and forces the lesson's style */ \
    X(15, "Mission::NoDamageMode", 0) X(16, "Player::RequestStyleChange", 0)
enum { GD_N = 17, GD_STRIPS = 4 };
typedef struct { const char* name; int strip; uint64_t ctor, fin; void* orig; uintptr_t fn; volatile LONG on; } GdNative;
#define GD_ROW(i, n, s) {n, s, 0, 0, 0, 0, 0},
static GdNative g_gd[GD_N] = {GD_LIST(GD_ROW)};
static volatile LONG g_gd_state;     // GD_* (trips_keepgear_calc.h)
static int g_gd_skipped;             // script calls skipped this trip
static uintptr_t g_gd_table;         // the script table's first entry {char* name, fn*}
static uintptr_t g_gd_reset;         // Item::ResetReserveItem
static uint8_t* g_gd_page;           // stub + trampoline, 64 bytes per native

// ---- skipping a call
// Every script binding is ctor(ctx, rcx) ... r = u16 ctx+0x10C; fin(ctx+0x110); return r (GdParse)
static uint64_t GdSkipNative(const GdNative* g, uint64_t vm) {
    __attribute__((aligned(16))) uint8_t ctx[0x400];
    memset(ctx, 0, sizeof ctx);
    ((void (*)(void*, uint64_t))g->ctor)(ctx, vm);
    uint16_t r = 0; memcpy(&r, ctx + 0x10C, 2);
    ((void (*)(void*))g->fin)(ctx + 0x110);
    return r;
}
static int GdSkip(const GdNative* g) {
    const KgState s = KgGet(); const uint32_t trip = s.cur.mission;
    if (!KgSkips(KgLevelOf(&s), g->strip, s.cur.stripped)) return 0;
    if (g->strip && !s.cur.stripped) {
        AcquireSRWLockExclusive(&g_kg_mx); if (g_kg.cur.mission == trip) g_kg.cur.stripped = 1; ReleaseSRWLockExclusive(&g_kg_mx);
        Log("KEEPGEAR trip 0x%X: its script takes items / gear (%s): those calls are skipped this trip", trip, g->name);
    }
    ++g_gd_skipped;
    Log("KEEPGEAR skipped script %s (%s)", g->name, g->strip ? "your items and gear stay" : "sandbox kit not given");
    return 1;
}
static __attribute__((noinline)) uint64_t GdCall(GdNative* g, uint64_t a, uint64_t b, uint64_t c, uint64_t d) {
    if (GdSkip(g)) return GdSkipNative(g, a);
    return ((uint64_t (*)(uint64_t, uint64_t, uint64_t, uint64_t))g->orig)(a, b, c, d);
}
#define GD_DETOUR(i, n, s) static uint64_t h_gd_##i(uint64_t a, uint64_t b, uint64_t c, uint64_t d) { return GdCall(&g_gd[i], a, b, c, d); }
GD_LIST(GD_DETOUR)
#define GD_PTR(i, n, s) (void*)h_gd_##i,
static void* const g_gd_detour[GD_N] = {GD_LIST(GD_PTR)};

// ---- finding the natives
static __attribute__((noinline)) int GdCopy(void* d, uintptr_t s, size_t n) { __try { memcpy(d, (const void*)s, n); return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }
static uintptr_t GdImageEnd(void) {
    IMAGE_DOS_HEADER dos; IMAGE_NT_HEADERS64 nt;
    if (!GdCopy(&dos, B, sizeof dos) || dos.e_magic != IMAGE_DOS_SIGNATURE || !GdCopy(&nt, B + dos.e_lfanew, sizeof nt) || nt.Signature != IMAGE_NT_SIGNATURE) return 0;
    return B + nt.OptionalHeader.SizeOfImage;
}
static __attribute__((noinline)) uintptr_t GdFindRun(uintptr_t lo, uintptr_t hi, const uint8_t* nb, size_t n, size_t align) {
    __try {
        for (const uint8_t* cur = (const uint8_t*)lo; (uintptr_t)cur + n <= hi;) {
            const uint8_t* f = (const uint8_t*)memchr(cur, nb[0], hi - (uintptr_t)cur - n + 1);
            if (!f) return 0;
            if ((uintptr_t)f % align == 0 && !memcmp(f, nb, n)) return (uintptr_t)f;
            cur = f + 1;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return 0;
}
// n bytes in the readable parts of the game's image, from `from` on; 0 = not there
static uintptr_t GdFind(uintptr_t from, uintptr_t end, const void* needle, size_t n, size_t align) {
    MEMORY_BASIC_INFORMATION m;
    for (uintptr_t a = from; a < end && VirtualQuery((void*)a, &m, sizeof m);) {
        const uintptr_t next = (uintptr_t)m.BaseAddress + m.RegionSize;
        const DWORD rd = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
        if (m.State == MEM_COMMIT && (m.Protect & rd) && !(m.Protect & PAGE_GUARD)) {
            const uintptr_t f = GdFindRun(a, next < end ? next : end, (const uint8_t*)needle, n, align);
            if (f) return f;
        }
        if (next <= a) break;
        a = next;
    }
    return 0;
}
// one table entry: 1 = {name with "::", function}, both in the image
static int GdEntry(uintptr_t p, uintptr_t end, char* name, size_t cap, uint64_t* fn) {
    uint64_t nm = 0;
    if (!Rd64(p, &nm) || !Rd64(p + 8, fn) || nm <= B || nm >= end || *fn <= B || *fn >= end) return 0;
    memset(name, 0, cap);
    if (!GdCopy(name, nm, cap - 1)) return 0;
    for (const char* c = name; *c; ++c) if (*c < 0x20 || *c > 0x7E) return 0;
    return strstr(name, "::") != 0;
}
// the script native table {char* name, fn*}: from the string "Mission::BossBattleMode" to the pointer to it, then back to the first entry
static void GdLookup(GdNative* list, int n) {  // their functions, from the table found
    const uintptr_t end = GdImageEnd(); uint64_t fn; char nm[96];
    uintptr_t p = g_gd_table;
    for (int k = 0; p && k < 8192 && GdEntry(p, end, nm, sizeof nm, &fn); ++k, p += 16) {
        for (int i = 0; i < n; ++i) if (!list[i].fn && !strcmp(nm, list[i].name)) list[i].fn = (uintptr_t)fn;
        if (!strcmp(nm, "Item::ResetReserveItem")) g_gd_reset = (uintptr_t)fn;
    }
}
static int GdFindTable(void) {
    static const char key[] = "Mission::BossBattleMode";
    const uintptr_t end = GdImageEnd(); uintptr_t s = 0, p; uint64_t va, fn; char nm[96];
    if (!end) return 0;
    for (uintptr_t from = B; (s = GdFind(from, end, key, sizeof key, 1)) != 0; from = s + 1) { char prev = 1; if (GdCopy(&prev, s - 1, 1) && !prev) break; }
    if (!s) return 0;
    va = s;
    if (!(p = GdFind(B, end, &va, 8, 8))) return 0;
    for (int k = 0; k < 4096 && GdEntry(p - 16, end, nm, sizeof nm, &fn); ++k) p -= 16;
    g_gd_table = p;
    GdLookup(g_gd, GD_N);
    return 1;
}
static int GdFindNatives(GdNative* list, int n) {  // others in the tool: 1 = all of them are in the table
    if (!g_gd_table && !GdFindTable()) return 0;
    GdLookup(list, n);
    for (int i = 0; i < n; ++i) if (!list[i].fn) return 0;
    return 1;
}
static uint64_t GdCallTarget(const uint8_t* b, uint64_t at) {
    int32_t r; memcpy(&r, b + 1, 4);
    const uint64_t t = at + 5 + (int64_t)r;
    return b[0] == 0xE8 && t > B && t < GdImageEnd() ? t : 0;
}
static int GdParse(uintptr_t fn, uint64_t* ctor, uint64_t* fin) {  // the binding's ctor and fin
    uint8_t b[0x500]; int c = 0, f = 0;
    if (!GdCopy(b, fn, sizeof b) || !KgParseBinding(b, sizeof b, &c, &f)) return 0;
    *ctor = GdCallTarget(b + c, fn + c); *fin = GdCallTarget(b + f, fn + f);
    return *ctor && *fin;
}
// HcChainHead's exit: the moved first instructions and on into the function, or the other module's hook
typedef struct { uint8_t* site; uint8_t* tramp; int nhead; void** slot; } GdHookCtx;
static void GdBack(void* ctx, const uint8_t* head, int chained, uintptr_t prev) {
    static const uint8_t jmp[6] = {0xFF, 0x25, 0, 0, 0, 0};  // jmp [rip+0]
    const GdHookCtx* c = (const GdHookCtx*)ctx; uint8_t* w = c->tramp;
    const uint64_t to = chained ? (uint64_t)prev : (uint64_t)(uintptr_t)(c->site + c->nhead);
    if (!chained) { memcpy(w, head, (size_t)c->nhead); w += c->nhead; }
    memcpy(w, jmp, 6); memcpy(w + 6, &to, 8);
    FlushInstructionCache(GetCurrentProcess(), c->tramp, 32);
    *c->slot = c->tramp; MemoryBarrier();  // before the function's start is exchanged: the detour may run right after
}
// one hook at a function's own first bytes: stub = our jump to the detour, tramp = the way on. 1 = on
static int GdPut(uint8_t* site, const uint8_t* head, int n, uint8_t* stub, uint8_t* tramp, void* detour, void** slot, int* chained) {
    uintptr_t prev = 0; GdHookCtx ctx = {site, tramp, n, slot};
    stub[0] = 0xFF; stub[1] = 0x25; memset(stub + 2, 0, 4); memcpy(stub + 6, &detour, 8);  // jmp [rip+0] -> detour
    return HcChainHead(site, head, (unsigned)n, (uintptr_t)stub, GdBack, &ctx, chained, &prev) == HC_OK;
}
static int GdHookTo(GdNative* g, void* detour, int i, const char** why) {  // i = its place in the page
    uint8_t head[16];
    if (!g->fn) { *why = "not in the script table"; return 0; }
    if (!GdParse(g->fn, &g->ctor, &g->fin)) { *why = "binding layout not recognised"; return 0; }
    if (!GdCopy(head, g->fn, sizeof head)) { *why = "not readable"; return 0; }
    uintptr_t dest = 0; int chained = 0, n = KgHeadLen(head);
    if (!n) {  // another module's hook is on it: chain to it (HcChainHead takes a jump whatever the stock bytes are)
        if (!HcForeignJump((const uint8_t*)g->fn, head, &dest)) { *why = "function start not recognised"; return 0; }
        n = 5; memset(head, 0xCC, sizeof head);
    }
    if (!g_gd_page && !(g_gd_page = HcNearPage((const uint8_t*)g->fn, 0x1000))) { *why = "no memory near the game code"; return 0; }
    uint8_t* stub = g_gd_page + i * 64;
    if (!GdPut((uint8_t*)g->fn, head, n, stub, stub + 32, detour, &g->orig, &chained)) { *why = "the hook could not be written"; return 0; }
    InterlockedExchange(&g->on, 1);
    Log("KEEPGEAR guard on %s (+%llX%s)", g->name, (unsigned long long)(g->fn - B), chained ? ", chained" : "");
    return 1;
}
static int GdHook(int i, const char** why) { return GdHookTo(&g_gd[i], g_gd_detour[i], i, why); }

// ---- the game's reserve flag + restore, parsed from Item::ResetReserveItem:
// mov rcx,[g1]; call IsReserved; test ax,ax; jz; ... mov rcx,[g2]; call Restore
static uint64_t g_gd_isRes, g_gd_isResArg, g_gd_restore, g_gd_restoreArg;
static void GdParseRestore(void) {
    uint8_t b[0x120]; int i = 0, j = 0; int32_t d1, d2;
    if (!g_gd_reset || !GdCopy(b, g_gd_reset, sizeof b) || !KgParseReset(b, sizeof b, &i, &j)) return;
    memcpy(&d1, b + i + 3, 4); memcpy(&d2, b + j + 3, 4);
    const uint64_t f1 = GdCallTarget(b + i + 7, g_gd_reset + i + 7), f2 = GdCallTarget(b + j + 7, g_gd_reset + j + 7);
    if (!f1 || !f2) return;
    g_gd_isResArg = g_gd_reset + i + 7 + (int64_t)d1; g_gd_restoreArg = g_gd_reset + j + 7 + (int64_t)d2;
    g_gd_restore = f2; MemoryBarrier(); g_gd_isRes = f1;
}
static int GdReserved(void) {  // 1 / 0, -1 = unknown
    uint64_t a = 0;
    if (!g_gd_isRes || !Rd64(g_gd_isResArg, &a) || !a) return -1;
    __try { return ((int16_t (*)(uint64_t))g_gd_isRes)(a) != 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
// atStart: the flag when the trip began, read at the start itself: the arena's script can run before the first tick. due: owed to the player
static struct { int trip, atStart, due; DWORD tCalm; } g_gd_net = {0, -1, 0, 0};
static void GdBegin(void) {
    if (g_gd_net.trip) return;  // from trip to trip: the first one's flag counts
    g_gd_net.atStart = g_gd_net.due ? 0 : GdReserved(); g_gd_net.trip = 1; g_gd_net.due = 0;
}
// the player stands in a loaded world whose missions leave the gear alone, in a mission that does too
static int GdCalm(void) {
    uint32_t mis = 0, mode = 0; uint8_t jr = 0;
    if (KgLoading() || KgBusy() || !PlayerChar() || StageState() != 5 || !MsRead(&mis, &jr, &mode)) return 0;
    const int w = CurWorld();
    return w > 0 && !KgStripsWorld(w, as_kg_worlds) && !(mis && KgStripsWorld(KgRowWorld(mis), as_kg_worlds));
}
static int RnOn(void);  // trips_writers.h: in a run the stash is where the player's items belong, and only the load of his save brings them back
static void GdGiveBack(void) {
    const DWORD now = GetTickCount(); uint64_t a = 0;
    if (!GdCalm()) { g_gd_net.tCalm = 0; return; }
    if (!g_gd_net.tCalm) { g_gd_net.tCalm = now | 1u; return; }
    if (now - g_gd_net.tCalm < KG_MISSION_MS) return;  // a lesson about to load names its mission before the loading starts
    const int r = GdReserved();
    if (r < 0 || RnOn()) return;
    g_gd_net.due = 0; g_gd_net.tCalm = 0;
    if (!r || !Rd64(g_gd_restoreArg, &a) || !a) return;
    __try { ((void (*)(uint64_t))g_gd_restore)(a); Log("KEEPGEAR SAFETY NET: items were stashed during the trip; the game's own restore put them back (now %d)", GdReserved()); }
    __except (EXCEPTION_EXECUTE_HANDLER) { Log("KEEPGEAR SAFETY NET: the restore raised an exception"); }
}
static void GdTick(int trip) {  // KeepGearTick: a trip runs / none
    if (RnOn()) { g_gd_net.trip = g_gd_net.due = 0; g_gd_net.atStart = -1; g_gd_net.tCalm = 0; return; }
    if (trip) { GdBegin(); return; }
    if (g_gd_net.trip) {
        const int r = GdReserved();
        Log("KEEPGEAR trip over: %d script item / gear calls skipped, reserve flag start %d now %d", g_gd_skipped, g_gd_net.atStart, r);
        g_gd_net.trip = 0; g_gd_net.tCalm = 0; g_gd_skipped = 0;
        g_gd_net.due = g_gd_state != GD_OFF && g_gd_net.atStart == 0 && r != 0;  // not readable now (a load): looked at again before giving back
    }
    if (g_gd_net.due) GdGiveBack();
}

// ---- install
static int GdTry(int last) {  // 1 = everything is in
    int n = 0, strips = 0; const char* why = "";
    if (!g_gd_table && !GdFindTable()) { if (last) Log("KEEPGEAR: the game's script table was not found"); return 0; }
    for (int i = 0; i < GD_N; ++i) {
        if (!g_gd[i].on && !GdHook(i, &why)) { if (last) Log("KEEPGEAR: %s not guarded: %s", g_gd[i].name, why); continue; }
        ++n; strips += g_gd[i].strip;
    }
    if (!g_gd_isRes) GdParseRestore();
    if (strips == GD_STRIPS) InterlockedExchange(&g_gd_state, GD_WORKS);
    return n == GD_N && g_gd_isRes;
}
enum { GD_TRIES = 60 };  // the game's code can still be packed when the tool loads: about two minutes
static void GdInstall(int waitMs) {
    if (!TpSetting(N3TRIPS_SET_KEEP_GEAR)) {
        Log("KEEPGEAR: off ([Rematch] KeepGearInArenas = 0): sandbox arenas (tutorial / dojo) can take your items and gear");
        InterlockedExchange(&g_gd_state, GD_OFF);
        for (int i = 1; i <= GD_TRIES && !g_gd_isRes; ++i) {  // whether his things are put away is asked all the same (KeepGearTick)
            if (g_gd_table || GdFindTable()) GdParseRestore();
            if (!g_gd_isRes && i < GD_TRIES) Sleep((DWORD)waitMs);
        }
        return;
    }
    int all = 0;
    for (int i = 1; i <= GD_TRIES && !(all = GdTry(i == GD_TRIES)); ++i) if (i < GD_TRIES) Sleep((DWORD)waitMs);
    if (g_gd_state != GD_WORKS) InterlockedExchange(&g_gd_state, GD_FAILED);
    int n = 0; for (int i = 0; i < GD_N; ++i) n += g_gd[i].on != 0;
    Log("KEEPGEAR: %d/%d script natives guarded during trips (%s); reserve safety net %s", n, GD_N,
        g_gd_state == GD_WORKS ? "your items and gear are safe" : "NOT safe: arenas that take items and gear are refused", g_gd_isRes ? "on" : "OFF");
    if (!all) PSkip_Off("Trips", g_gd_state == GD_WORKS ? "part of the gear protection in arenas" : "gear protection in arenas (tutorial / dojo arenas are refused)", "KeepGearInArenas");
}
static DWORD WINAPI GdWorker(LPVOID p) { (void)p; GdInstall(2000); return 0; }

// The service's gear_refusal (and the cross-world switch, TpWorldRefusal): 0 = a native mission load for this arena may start, else why not (static text)
static const char* TpGearRefusal(uint32_t mission, int world) {
    if (!KgStrips(KgRowWorld(mission), world, as_kg_worlds)) return 0;
    switch (g_gd_state) {
    case GD_WORKS: case GD_OFF: return 0;
    case GD_FAILED: return "this arena takes your items and gear, and they cannot be protected on this game version";
    default: return "this arena takes your items and gear, and their protection is still starting. Try again in a minute";
    }
}
// The same question for a switch into another world: no mission starts there, but the world's own area script runs, and whether that one takes
// gear could not be read from what we have. In the world the player already stands in no script runs: always fine.
static const char* TpWorldRefusal(const ArenaRow* r) { return r && CurWorld() != r->world && KgStripsWorld(r->world, as_kg_worlds) ? TpGearRefusal(r->mission, r->world) : 0; }
