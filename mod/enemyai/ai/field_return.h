// field_return.h - [Spawns] FieldBossesReturn: a beaten boss of the open field stands there again after the next rest (user 2026-12-28). On as shipped; 0 = he stays dead, as in the game.
// Why not the game's own "do it again" of lesser crucibles and enemy bases: that clears the kill records of the placements that belong to the crucible or base (row +18 / +1E; 3.1.1: 1E400DC). The nine bosses belong to none
// (both 0), so there is no spot and no menu for them, and a kill record of the save is nothing we clear.
// How: one function (3.1.1: 6F5134) answers "is he beaten for good?" for a placement, everywhere the game deals or builds somebody. Here it says no for the nine while the row is on, and nothing else changes: the record stays in
// the save, so the first-kill drops come once only. After that he is an ordinary enemy to the game: who dies is marked in the man (+11A) and comes with the next rest or load, never by walking away and back.
// The row counts from the next rest or load on (FrLatch), so nobody appears in the middle of a fight because of a click.
#pragma once
#include <stdint.h>
#define FR_N 9
static const uint32_t kFr[FR_N] = {48926, 52214, 52245, 155072, 4013495, 4022765, 4032077, 4043625, 8022607};   // open field, no script of the game hangs on their death
static int FrFind(uint32_t pid) { for (int i = 0; i < FR_N; ++i) if (kFr[i] == pid) return i; return -1; }
static int FrLatch(int latched, int want, int boundary) { return boundary ? want : latched; }
// said = the game's answer. row18 / row1E: his crucible / base, stays: the row's "stays dead" byte
static int FrDead(int said, int live, uint32_t pid, uint32_t row18, uint32_t row1E, int stays) { return said && !(live && stays && !row18 && !row1E && FrFind(pid) >= 0); }
#ifndef RX_PURE_ONLY
static int g_fr_want, g_fr_latch, g_fr_hook; static volatile LONG g_fr_live; static volatile LONG64 g_fr_man[FR_N]; static uint8_t* g_fr_at;
static uint8_t (*o_fr_dead)(uint64_t);
static uint8_t h_fr_dead(uint64_t w) {   // from worker threads too
    const uint8_t said = o_fr_dead(w); if (!said || !g_fr_live) return said;
    __try { const uint64_t row = *(volatile uint64_t*)(w + 0x18); const uint32_t pid = *(volatile uint32_t*)(w + 0x20); if (!row || *(volatile uint32_t*)row != pid) return said;
        if (FrDead(said, 1, pid, *(volatile uint16_t*)(row + 0x18), *(volatile uint16_t*)(row + 0x1E), *(volatile uint8_t*)(row + 0xB))) return said;
        g_fr_man[FrFind(pid)] = (LONG64)w; return 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return said; } }
static void FrFindSite(void) {   // at the start: the search is not for the middle of a frame
    static AiPat P[1] = {{"48 89 5C 24 08 48 89 74 24 10 48 89 7C 24 18 41 57 48 83 EC 20 48 8B 59 18 45 33 FF 48 8B F1 48 85 DB 74 ?? 48 8B 3D ?? ?? ?? ?? 66 44 39 7B 18 0F 85 ?? ?? ?? ?? 66 44 39 7B 1E"}};
    AiFind(P, 1); if (P[0].hits == 1) g_fr_at = (uint8_t*)P[0].at; else Log("FIELD BOSSES: the check for beaten ones was found %d times (need 1): they stay dead", P[0].hits); }
static void FrTick(void) {   // after RestTick
    static int rest, deal = 1, told[FR_N]; static ULONGLONG t; static int load; const int ld = AiLoading(), kneel = RestNew(&rest); if (kneel || (ld && !load)) ++deal; load = ld;
    const int l = FrLatch(g_fr_latch, g_fr_want, kneel || ld || !PlayerChar());
    if (l && !g_fr_hook && g_fr_at) { static const uint8_t pro[15] = {0x48,0x89,0x5C,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x48,0x89,0x7C,0x24,0x18}; g_fr_hook = AI_HOOK(o_fr_dead, g_fr_at, pro, 5, h_fr_dead, "FIELD BOSSES check") ? 1 : -1; }
    if (l != g_fr_latch) { g_fr_latch = l; Log("FIELD BOSSES: beaten ones %s", !l ? "stay dead from now on, as in the game" : g_fr_hook == 1 ? "come back with this and every later rest or load" : "cannot come back: no hook on this game version"); }
    g_fr_live = g_fr_hook == 1 && g_fr_latch && g_am_state && !AiSession();
    const ULONGLONG now = GetTickCount64(); if (g_fr_hook != 1 || ld || now - t < 500) return; t = now;
    for (int i = 0; i < FR_N; ++i) { const uint64_t w = (uint64_t)g_fr_man[i]; uint64_t man = 0, cur = 0, max = 0; uint32_t pid = 0, chr = 0; if (!w || told[i] == deal) continue;
        if (!RxRd32(w + 0x20, &pid) || pid != kFr[i]) { g_fr_man[i] = 0; continue; } if (!Rd64(w, &man) || !man || !ActorHp(man, &cur, &max) || !cur || !RxRd32(w + 0x28, &chr)) continue;
        told[i] = deal; g_fr_man[i] = 0; Log("FIELD BOSSES: placement %u was beaten and is back (character %u, %llu HP); the kill record of the save is untouched", pid, chr, (unsigned long long)max); } }
#endif
