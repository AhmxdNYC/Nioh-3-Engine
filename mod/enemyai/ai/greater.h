// greater.h - the greater Crucibles at run time: the places of greater_hand.h, and nobody else (user 2026-12-29 13:49: "while we're inside a story crucible spawns need to be consistent"; 15:36: "Write all greater crucibles by
// hand"). Every place is a group like a pocket (found_groups.h, EL_NGH0 on): decided when you come within reach, remembered with the spots of its people (persist.h), placed out of your sight (popin.h). What is different:
//   - it lives while somebody lives whom the GAME placed there, on that floor, wherever he has walked to; its middle is always the place itself, so its people stand the same way at every visit
//   - its floor is known (GhFor): ground 3.5 m below to 2 m above it, never the hall under the gallery; the shrine or the bed 50 m above does not push it away
//   - camps, pockets and found groups answer "nobody" there (spawn_seed_game.h SdPrime0), no ambush, no lone enemy, no thinning
//   - beside a boss of the game nothing changes: the old groups there keep the number boss_limit.h gives them, and no place of ours lies there
// The same in every world while KeepFixed is on, and with random spawns too. KeepFixed off and another world: that world decides, as before. Wave fights inside them stand in crucible_hand.h. Part of elite.h. Tests: tests/ai/greater_test.c
#pragma once
// which Crucible, by the table most of the enemies round about are from: in the open field (mission 0) and in the mission of the same name, which has the same enemies
static int GhHere(void) { static ULONGLONG t; static uint64_t pl; static int is = -1; const ULONGLONG now = GetTickCount64(); if (now - t >= 500 || pl != g_ps_place) { t = now; pl = g_ps_place; int h, y; SdLook(0, &h, &y); is = SdCruTab(g_sd_map) ? g_sd_map : -1; } return is >= 0 && SdSeedAt(1) == SD_MASTER ? is : -1; }
// does this group of the old lists stand beside a boss, on his level? Then it is left to boss_limit.h, nothing here changes it
static int GhAtBoss(int owner, float x, float z) { const float r = owner < EL_NCAMP ? 3000.0f : 2500.0f; const uint64_t me = PlayerChar(); uint64_t l[RX_LIST_GUARD]; if (!me) return 1; const int n = RxList(l, RX_LIST_GUARD);
    for (int i = 0; i < n; ++i) { float at[3]; int w = 0; if (!RxAliveEnemy(l[i], me) || ElNotOriginal(l[i])) continue; if (!FgRow(l[i], at, &w)) { int ok = 1; for (int k = 0; k < 3; ++k) ok &= RxRdF(l[i] + 0x110 + 4 * k, &at[k]); if (!ok) continue; } if ((at[0] - x) * (at[0] - x) + (at[2] - z) * (at[2] - z) <= r * r && NbClose(at) >= 0) return 1; } return 0; }
static int GhCount(int q, float* my, float* mx, float* mz) {   // how many of the game's own live there, and the middle of the group
    const ElPocket* k = ElPk(q); g_el_gh = GhOf(EL_NCAMP + q); const int n = ElCampLive(k->cx, k->cz, 2500, my, mx, mz); if (g_el_gh && n) { *mx = (float)g_el_gh->x; *my = (float)g_el_gh->y; *mz = (float)g_el_gh->z; } g_el_gh = 0; return n; }
static int GhPrime(int owner, ULONGLONG now) {   // 1 = the list answers
    const GhRow* r = GhOf(owner); uint32_t a[3]; int n = 0; if (!g_ps_place) return 0;
    for (int i = 0; i < 3 && r->a[i] != CH_NO; ++i) { uint32_t c = GhKey(r, i); if (!c || AddBlocked(c)) continue; if (DlcShut(c) || (!ElDlcOn() && ElIsDlcType(c))) { const uint32_t s_ = DlcShut(c) ? WhSame(c) : 0; c = s_ ? s_ : PlInstead(c, r->pid + (uint32_t)i); if (!c || DlcShut(c)) continue; } a[n++] = c; }
    PsRec* e = PsExact(g_ps_place, owner); if (e && e->src && e->done == (PS_ADDS | PS_BOSS) && e->na == n && !e->nb && !memcmp(e->a, a, sizeof a[0] * (size_t)n)) { e->ok = 1; return 1; } if (e && e->src && e->used) return 1;
    const int kind = r->a[0] != CH_NO && GhHuman(r->a[0]) ? 1 : 2; e = PsPut(g_ps_place, owner, (float)r->x, (float)r->z, 0, PS_ADDS, kind, a, n, now); if (!e) return 0; PsPut(g_ps_place, owner, (float)r->x, (float)r->z, 0, PS_BOSS, kind, 0, 0, now);
    e->used = e->fresh = 0; e->src = SD_SRC_WORLD; e->ok = 1; e->tab = r->tab; Log("GREATER CRUCIBLE %s, %s: %d of ours (place %u, %d %d %d)", r->where, r->idea, n, r->pid, r->x / 100, r->y / 100, r->z / 100); return 1; }
