// base_tick.h - the sections of a base (base_sections.h) in the game. Part of elite.h (after greater.h: it needs the base's own counts).
// Who belongs to the base: the area id of his placement (row +18), ours by hud_count.h. The base you are in: [manager +A4]. Not called = his hearing is 0 (the game asks 20F348 how far he hears; nobody hears with 0) and he does not
// follow a fight beside him (pursuit_tick.h). Nothing else is taken from him, his eyes never, and he has his hearing again when the section is over, when you die or leave, at a load and when the overhaul goes off.
#pragma once
#include "base_sections.h"
static SnState g_sn; static int g_sn_most = 6; static uint32_t g_sn_area; static float (*o_sn_hear)(uint64_t sel);
static volatile LONG64 g_sn_sel[SN_N]; static volatile LONG g_sn_ns;   // who hears nothing. Read by the game's threads
static float h_sn_hear(uint64_t sel) { const LONG n = g_sn_ns; for (LONG i = 0; i < n && i < SN_N; ++i) if ((uint64_t)g_sn_sel[i] == sel) return 0; return o_sn_hear(sel); }
static void SnInstall(void) {
    if (g_sn_most <= 0) { Log("BASE sections off ([Pursuit] BaseSection 0)"); return; } AiPat P[1] = {{"49 8B 4F 10 E8 ?? ?? ?? ?? 44 0F 2F C8 0F 83"}}; AiFind(P, 1);
    static const uint8_t s[11] = {0x48, 0x83, 0xEC, 0x28, 0x4C, 0x8B, 0xC1, 0x48, 0x8B, 0x49, 0x08}; const uint64_t f = P[0].hits == 1 ? AiRel(P[0].at + 4) : 0;
    if (f) AI_HOOK(o_sn_hear, f, s, 7, h_sn_hear, "BASE sections: how far he hears"); if (!o_sn_hear) g_sn_most = 0;
    if (g_sn_most > 0) Log("BASE sections on: %d enemies are called at a time, the others come when they see you", g_sn_most); else Log("BASE sections off: the game's hearing is not where it was on the known version"); }
static void SnStop(void) { InterlockedExchange(&g_sn_ns, 0); SnEnd(&g_sn); memset(g_sn.no, 0, sizeof g_sn.no); g_sn_area = 0; }
static int SnAsleep(uint64_t c) { uint32_t h = 0;   /* not called: he knows of no fight elsewhere in the base */ return g_sn.n && g_sn_area && RxRd32(c + 4, &h) && !SnIn(&g_sn, h) && SnAreaOf(c, h) == g_sn_area; }
static int SnBusy(int camp) { if (!g_sn.n || !g_sn_area || camp < 0 || camp >= EL_NCAMP || HcCampArea(camp) != g_sn_area) return 0; int n = 0; const uint64_t pl = PlayerChar(); for (int i = 0; i < g_sn.n; ++i) { const uint64_t a = ActorByHandle(g_sn.m[i]); n += a && RxAliveEnemy(a, pl); } return n > 2; }   // ElJoin: who had no place yet comes when there is room
static __attribute__((noinline)) void SnTick(void) {
    static ULONGLONG last, left; const ULONGLONG now = GetTickCount64(); if (now - last < 250) return; last = now; const uint64_t me = PlayerChar(); float pp[4]; uint64_t hp = 1, mx = 0; if (g_sn_most <= 0) return;
    if (!g_am_state || !me || AiLoading() || AiSession() || !PlayerPos(pp) || (PlayerHp(&hp, &mx) && !hp)) { if (g_sn_area || g_sn.n || g_sn_ns) SnStop(); return; }
    const uint64_t c0 = HcMgr(); uint32_t cur = 0; if (!c0 || !RxRd32(c0 + 0xA4, &cur)) cur = 0; if (cur) left = now; if (cur && cur != g_sn_area) { SnStop(); g_sn_area = cur; } if (!g_sn_area) return; if (!cur && now - left > 20000) { SnStop(); return; }   // a fight that goes out through the gate is the same fight
    uint64_t l[RX_LIST_GUARD], who[SN_N]; static SnMan e[SN_N]; int n = 0; const int cnt = RxNear(l, RX_LIST_GUARD, me, 9000);
    for (int i = 0; i < cnt && n < SN_N; ++i) { const uint64_t c = l[i]; uint32_t h = 0, k = 0; if (!RxAliveEnemy(c, me) || !RxRd32(c + 4, &h) || !h || SnAreaOf(c, h) != g_sn_area) continue; SnMan* q = &e[n]; if (!RxRdF(c + 0x110, &q->x) || !RxRdF(c + 0x114, &q->y) || !RxRdF(c + 0x118, &q->z)) continue;
        q->h = h; q->d = hypotf(q->x - pp[0], q->z - pp[2]); q->aware = RxAwareRead(c) == 1; q->boss = RxHasBossBar(c) || (RxRd32(c, &k) && ElFindChr(k >> 4) >= 0); who[n++] = c; }
    const int r = SnStep(&g_sn, e, n, g_sn_most, now); static int nl; if (r && nl < 300) { ++nl; if (r == SN_NEW) Log("BASE section %d of area %u: %d come (the first one %.0f m from you), %d stay at their posts", g_sn.formed, g_sn_area, g_sn.n, (double)SnFirst(&g_sn, e, n) / 100.0, n - g_sn.n); else Log("BASE section %d is over: %s, %d of the base are left", g_sn.formed, r == SN_THIN ? "one man of it is left" : "nobody of it knows about you", n); }
    if (!g_sn.n) { InterlockedExchange(&g_sn_ns, 0); return; }
    int ns = 0; LONG64 sel[SN_N]; for (int i = 0; i < n; ++i) { uint64_t br = RxBrain(who[i]), s = 0; if (!br || !Rd64(br + 0x10, &s) || !s) continue; if (SnPost(&g_sn, e[i].h, e[i].aware, e[i].d) && ns < SN_N) sel[ns++] = (LONG64)s; }
    if (ns < g_sn_ns) InterlockedExchange(&g_sn_ns, ns); for (int i = 0; i < ns; ++i) InterlockedExchange64(&g_sn_sel[i], sel[i]); InterlockedExchange(&g_sn_ns, ns);
    const int w = SnNext(&g_sn, e, n, g_sn_most, now); if (w >= 0) { g_sn.last = now; if (!RxWake(who[w])) SnRefused(&g_sn, e[w].h); } }
