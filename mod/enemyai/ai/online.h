// online.h - online co-op, stage 0 of ONLINE_PLAN.md (user 2026-12-23 21:39 / 22:03): the overhaul is off as long as somebody else could be in your session. Nothing of ours is made for two PCs yet:
// enemies we add are not announced to the others, and every PC runs some of the enemies of a session. While it is off it only writes down what the next stages have to know (ONLINE lines).
// It sends nothing and changes nothing. Pure part: tests/ai/online_test.c.
#pragma once
#include <stdint.h>
typedef struct { int conn, mode, guest, players; } OnRaw;   // the net manager's "connected" byte, the play mode (1 = visitors, 2 = expedition co-op), am I a guest, how many players. -1 = not known
// is somebody else here? The two signs are independent of each other: either is enough. Connected, but alone and in no online mode = nobody a change could reach
static int OnIs(const OnRaw* r) {
    if (r->mode == 1 || r->mode == 2) return 1;
    if (r->conn == 0) return 0;
    if (r->conn < 0) return r->mode < 0;                       // no net manager found: the mode alone decides; neither is known = as if online
    return r->players < 0 || r->players >= 2;                  // connected: alone only if the game counts nobody else
}
#ifndef RX_PURE_ONLY
#include "../../common/scene_read.h"
static struct { uint64_t net; uint32_t aGuest, aCount; void* (*sync)(uint64_t); int ready, on; OnRaw r; ULONGLONG t, tl; int nlog; struct { uint32_t h; int own, want; uint8_t rec; } e[64]; int ne; } g_on;
static void OnInstall(void) {
    AiPat P[4]; memset(P, 0, sizeof P); P[0].p = "48 8B 05 ?? ?? ?? ?? 48 85 C0 74 07 8A 80 DC 01 00 00 C3 C3"; P[1].p = "48 8B 05 ?? ?? ?? ?? 48 85 C0 74 07 8A 80 D0 02 00 00 C3 C3"; P[2].p = "48 8B 05 ?? ?? ?? ?? 48 85 C0 74 07 8B 80 CC 02 00 00 C3 C3";
    P[3].p = "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 48 83 EC 20 33 DB 48 85 C9 74 26 8B 11 83 E2 0F 0F 85"; AiFind(P, 4);
    if (P[0].hits == 1) g_on.net = (uint64_t)(P[0].at + 7) + (int64_t)*(const int32_t*)(P[0].at + 3); if (P[1].hits == 1) g_on.aGuest = 0x2D0; if (P[2].hits == 1) g_on.aCount = 0x2CC; if (P[3].hits == 1) g_on.sync = (void* (*)(uint64_t))P[3].at;
    g_on.ready = 1; Log("ONLINE check: net manager %s, play mode %s, who runs an enemy %s", g_on.net ? "found" : "NOT found", N3OnlineCheck() == 1 ? "found" : "NOT found", g_on.sync ? "found" : "NOT found");
}
static void OnRead(OnRaw* r) {
    r->conn = r->mode = r->guest = r->players = -1; uint64_t n = 0, pm = 0;
    __try {
        if (g_on.net) { r->conn = 0; if (Rd64(g_on.net, &n) && n) { r->conn = *(volatile uint8_t*)(n + 0x1DC) != 0; if (g_on.aGuest) r->guest = *(volatile uint8_t*)(n + g_on.aGuest) != 0; if (g_on.aCount) r->players = *(volatile int32_t*)(n + g_on.aCount); } }
        if (N3OnlineCheck() == 1) { r->mode = 0; if (Rd64(g_n3_pm, &pm) && pm) r->mode = *(volatile int32_t*)(pm + 0x34); }
    } __except (EXCEPTION_EXECUTE_HANDLER) { r->conn = r->mode = -1; }
}
// what the enemies near you look like from this PC: who runs them, what they do. Both PCs' logs side by side show what the game shares
static __attribute__((noinline)) void OnProbe(ULONGLONG now) {
    const uint64_t me = PlayerChar(); if (!me || g_on.nlog > 40000) return; uint64_t l[RX_LIST_GUARD]; const int n = RxList(l, RX_LIST_GUARD); int k = 0; char m[700]; int w = 0; const int full = now - g_on.tl >= 500; if (full) g_on.tl = now;
    for (int i = 0; i < n && k < 12; ++i) { uint32_t h = 0, key = 0; if (!RxAliveEnemy(l[i], me) || RxDist(l[i], me) > 6000 || RxDist(l[i], me) < 0 || !RxRd32(l[i], &key) || !RxRd32(l[i] + 4, &h) || !h) continue; ++k;
        int own = -1, want = -1, rec = 0; if (g_on.sync) { __try { const int32_t* s = (const int32_t*)g_on.sync(l[i]); if (s) { rec = 1; own = s[0]; want = s[1]; } } __except (EXCEPTION_EXECUTE_HANDLER) { g_on.sync = 0; Log("ONLINE: asking who runs an enemy faulted, not asked again"); } }
        int j = 0; while (j < g_on.ne && g_on.e[j].h != h) ++j; const int fresh = j == g_on.ne; if (fresh) { if (g_on.ne < 64) ++g_on.ne; else j = (int)(h % 64); }
        if (fresh || g_on.e[j].h != h || g_on.e[j].own != own || g_on.e[j].want != want || g_on.e[j].rec != rec) { ++g_on.nlog; Log("ONLINE enemy 0x%X character %u slot %u: record %s, run by %d, wanted by %d%s", h, key >> 4, h >> 28, rec ? "yes" : "NO", own, want, fresh ? " (new)" : ""); g_on.e[j].h = h; g_on.e[j].own = own; g_on.e[j].want = want; g_on.e[j].rec = (uint8_t)rec; }
        if (full && w < (int)sizeof m - 60) { uint64_t c = 0, mx = 0; ActorHp(l[i], &c, &mx); const uint64_t ct = RxCtrl(l[i]); w += snprintf(m + w, sizeof m - (size_t)w, " | 0x%X act 0x%X hp %d by %d", h, ct ? ActIdOf(ct) : 0, mx ? (int)(c * 1000 / mx) : -1, own); } }
    if (full && w) { ++g_on.nlog; Log("ONLINE state%s", m); }
}
static void AiRemoveAll(void);   // ai_host.h
static void OnTick(void) {   // 4 times a second while alone, 10 times in a session
    if (!g_on.ready) return; const ULONGLONG now = GetTickCount64(); if (now - g_on.t < (g_on.on ? 100u : 250u)) return; g_on.t = now;
    OnRaw r; OnRead(&r); const int on = OnIs(&r);
    if (memcmp(&r, &g_on.r, sizeof r)) { if (g_on.nlog++ < 40000) Log("ONLINE: connected %d, play mode %d, guest %d, players %d -> %s", r.conn, r.mode, r.guest, r.players, on ? "somebody else can be here" : "you are alone"); g_on.r = r; }
    if (on != g_on.on) { g_on.on = on; g_on.ne = 0; SYSTEMTIME u; GetSystemTime(&u); Log("ONLINE %s (UTC %02d:%02d:%02d.%03d): %s", on ? "session" : "session over", u.wHour, u.wMinute, u.wSecond, u.wMilliseconds, on ? "the AI overhaul is OFF until you are alone again, enemies it added are taken away" : "the AI overhaul works as set again"); if (on) AiRemoveAll(); }
    if (on) OnProbe(now);
}
#endif
