// trips_gate_foe.h - the Return object is not in the world while an enemy is (the user, 12-24). Two parts: which enemies are there, read from the game's own
// table of characters as every other mod does (common/game_readers.h, boss_spawn.h), and taking the object away. The rule: trips_gate_calc.h TgFoeStep.
// Taking away: the game's own delete, the one its scripts use too (Mission::DeleteMissionAllGadget). It takes the object, its model and its prompt out at
// once and clears every reference to it. A byte in the object's row is NOT enough: it only says "gone at the next reset of the area", and our object is
// made with it set (a dump of 12-24; the first version relied on it, 0 of 3 went in the user's game). kTgGone is the reset's code with the call in it.
// Included by trips_gate.h. Game thread, except TgFoeFind (the tool's worker).
#pragma once
#include "../../common/player_style_calc.h"  // N3PsMatch, N3PsU32
static const char kTgGone[] = "44 38 ?? ?? ?? 00 00 74 ?? FF 50 20 48 85 C0 74 ?? 48 8B 07 48 8B CF FF 50 20 48 8B C8 E8 ?? ?? ?? ?? EB";
static const char kTgGoneMgr[] = "48 8B 0D ?? ?? ?? ?? 48 8B D3 48 83 C4 20 5B E9";  // in the delete: its manager, then the rest of it
static const char kTgGoneBusy[] = "83 BD ?? ?? 00 00 00";                            // in the rest: it waits while the manager's list is being walked
typedef struct { uint64_t del, mgr; uint32_t busy, byte; } TgGoneAt;                 // mgr: where the pointer to the manager is
static TgGoneAt g_tg_goneAt; static volatile LONG g_tg_gone = -1;                    // 1 = found, 0 = not on this game version, -1 = not looked yet
static uint64_t g_tg_goneTold;  // game thread: the object the game was told to delete. Once each, never twice
static const uint8_t* TgFirstOf(const uint8_t* p, uint32_t n, const uint8_t* lo, const uint8_t* hi, const char* pat) {
    if (p < lo || p >= hi || (uint64_t)(hi - p) < n + 32) return 0;
    for (uint32_t i = 0; i < n; ++i) if (N3PsMatch(p + i, hi, pat)) return p + i;
    return 0;
}
static int TgGoneIn(const uint8_t* p, const uint8_t* e, const uint8_t* lo, const uint8_t* hi, TgGoneAt* o) {  // how often it is in p..e; lo..hi: the game's image
    int n = 0;
    for (; p < e && (p = (const uint8_t*)memchr(p, 0x44, (size_t)(e - p))) != 0; ++p) {
        if (!N3PsMatch(p, e, kTgGone)) continue;
        ++n; memset(o, 0, sizeof *o);
        const uint8_t* const d = (const uint8_t*)N3PsCall(p, 30); const uint8_t* const m = TgFirstOf(d, 0x40, lo, hi, kTgGoneMgr); if (!m) continue;
        const uint8_t* const w = TgFirstOf((const uint8_t*)N3PsCall(m, 16), 0x40, lo, hi, kTgGoneBusy); if (!w) continue;
        o->del = (uint64_t)(uintptr_t)d; o->mgr = (uint64_t)(uintptr_t)(m + 7 + (int32_t)N3PsU32(m, 3)); o->busy = N3PsU32(w, 2); o->byte = N3PsU32(p, 3);
    }
    return n;
}
static __attribute__((noinline)) void TgFoeFind(void) {
    TgGoneAt at; int n = 0; memset(&at, 0, sizeof at);
    if (g_tg_gone >= 0) return;
    __try {
        const IMAGE_NT_HEADERS64* nt = (const IMAGE_NT_HEADERS64*)(B + ((const IMAGE_DOS_HEADER*)B)->e_lfanew);
        const IMAGE_SECTION_HEADER* sh = IMAGE_FIRST_SECTION(nt); const uint8_t* const lo = (const uint8_t*)B, * const hi = lo + nt->OptionalHeader.SizeOfImage;
        for (int k = 0; k < nt->FileHeader.NumberOfSections; ++k) {
            if (!(sh[k].Characteristics & IMAGE_SCN_MEM_EXECUTE) || sh[k].Misc.VirtualSize < 64) continue;
            const uint8_t* p = lo + sh[k].VirtualAddress; TgGoneAt a;
            const int f = TgGoneIn(p, p + sh[k].Misc.VirtualSize, lo, hi, &a); if (f) { n += f; at = a; }
        }
        if (n != 1 || !at.del || at.mgr < (uint64_t)(uintptr_t)lo || at.mgr + 8 > (uint64_t)(uintptr_t)hi || at.byte < 0x80 || at.byte > 0x400) n = 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) { n = 0; }
    g_tg_goneAt = at;
    InterlockedExchange(&g_tg_gone, n == 1);
    Log("GATE: taking the Return object out of the world: %s", n == 1 ? "the game's own delete found" : "not on this game version, it stays but does nothing while enemies are there");
}
// the game's row of our object: [[mgr] + 0x48] -> +0x18 rows, +0x20 count; a row = {type << 4 | 6, id, row pointer}
static __attribute__((noinline)) uint64_t TgRow(uint32_t id) {
    uint64_t cm = 0, c0 = 0, m = 0, r = 0, n = 0, w = 0;
    if (!GrRd64(Grva(0x45B9E40), &cm) || !cm || !Rd64(cm, &c0) || !c0 || !Rd64(c0 + 0x48, &m) || !m || !Rd64(m + 0x18, &r) || !r || !Rd64(m + 0x20, &n) || n > 100000) return 0;
    __try {
        for (uint64_t i = 0; i < n; ++i, r += 16) {
            if (*(const volatile uint32_t*)r != (0x353u << 4 | 6u) || *(const volatile uint32_t*)(r + 4) != id) continue;
            w = *(const volatile uint64_t*)(r + 8);
            return w && *(const volatile uint32_t*)(w + 0x74) == 0x353 && *(const volatile uint32_t*)(w + 0x78) == id ? w : 0;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return 0;
}
// Takes it out. 1 = it is still in the world (asked again next tick), 0 = it is not, -1 = not known how
static __attribute__((noinline)) int TgGone(uint32_t id) {
    const uint64_t w = g_tg_gone > 0 ? TgRow(id) : 0;
    if (g_tg_gone <= 0) return -1;
    if (!w) { g_tg_goneTold = 0; return 0; }
    __try {
        uint64_t (*const obj)(uint64_t) = (uint64_t (*)(uint64_t))(*(uint64_t**)w)[0x20 / 8]; const uint64_t o = obj(w);
        if (!o) { g_tg_goneTold = 0; return 0; }
        const uint64_t m = *(const volatile uint64_t*)g_tg_goneAt.mgr;
        if (o == g_tg_goneTold || !m || *(const volatile int32_t*)(m + g_tg_goneAt.busy)) return 1;  // the list is being walked: the delete would wait, perhaps for us
        g_tg_goneTold = o;
        *(volatile uint8_t*)(w + g_tg_goneAt.byte) = 1;  // a reset of the area does not bring it back
        ((void (*)(uint64_t))g_tg_goneAt.del)(o);
        if (obj(w)) return 1;
        g_tg_goneTold = 0; return 0;  // the next one may get the same address
    } __except (EXCEPTION_EXECUTE_HANDLER) { InterlockedExchange(&g_tg_gone, 0); Log("GATE: taking the Return object away faulted, not tried again"); return -1; }
}

// The enemies round `at`: 1 and more = that many live, 0 = none, -1 = the list cannot be read. *dying: dead ones whose body is still there.
// Enemy = another team than the player's, as the game's own target check says (a spirit or helper is on the player's), with health of its own.
static struct { uint32_t handle; int team; float d; uint64_t hp; } g_tg_foeSeen;  // the nearest, for the log
static __attribute__((noinline)) int TgFoes(const float* at, int* dying) {
    static uint64_t cur[1024];
    const uint64_t me = PlayerChar(); const int n = Actors(cur, 1024), team = ActorTeam(me);
    int live = 0, own = 0; float best = 0;
    *dying = 0;
    if (!me || team < 0) return -1;
    for (int i = 0; i < n; ++i) {
        const uint64_t a = cur[i]; float p[3]; int dead = 0; uint64_t hp = 0, most = 0;
        if (a == me) { own = 1; continue; }
        const int t = ActorTeam(a);
        if (t < 0 || t == team) continue;
        __try { memcpy(p, (const void*)(a + 0x110), sizeof p); } __except (EXCEPTION_EXECUTE_HANDLER) { continue; }
        const float d = TgFlat(p, at);
        if (!(d < TG_FOE_U) || !(fabsf(p[1] - at[1]) < TG_FOE_UP)) continue;
        const int gone = ActorDeadNow(a, &dead, &hp, &most);
        if (!most) continue;  // no health of its own: scenery
        if (gone) { ++*dying; continue; }
        if (!live++ || d < best) { best = d; g_tg_foeSeen.d = d; g_tg_foeSeen.team = t; g_tg_foeSeen.hp = hp; __try { g_tg_foeSeen.handle = *(const volatile uint32_t*)(a + 4); } __except (EXCEPTION_EXECUTE_HANDLER) { g_tg_foeSeen.handle = 0; } }
    }
    return own ? live : -1;
}
