// breakoff.h - [GroupAI] BreakOff (user 2026-12-23: "they spend all their ki on channelling moves and don't break out of said moves when I move out of distance ...
// as soon as we disengage they should cut their attacks and pursue aggressively"). A human enemy (soldier, elite, master, human boss) in a string of attacks: every time one attack of
// the string ends and the next one begins (or a looping attack starts over) he looks where you are. Out of his reach and not coming closer: the string ends there and he comes after you with
// an attack of his own that covers the distance, else a dash forward and his next attack at once. The first attack of a string is never cut (it may be the leap that closes the gap),
// nor is a grab, nor anything a yokai, a mage or an alchemist does. Pure part tested by tests/ai/breakoff_test.c.
#pragma once
#include <stdint.h>
enum { BO_GAP_MS = 120, BO_CLOSING = 200 };   // two attacks this close together are one string; coming nearer at this many cm/s since the last seam = his string carries him to you
typedef struct { uint64_t chr, end, t; uint32_t act; float fr; int d, n, atk; uint64_t cd; } BoS;
// one look at him. atk: his act is an attack. Returns 1 at a seam of a string while you are out of reach, 2 at any seam while nothing can hit you (safe: iframe.h, a finishing move for example)
static int BoStep(BoS* s, uint32_t act, int atk, float fr, int d, int reach, int safe, uint64_t now) {
    int seam = 0;
    if (!atk) { if (s->atk) s->end = now; s->atk = 0; if (s->n && now - s->end > BO_GAP_MS) s->n = 0; s->act = act; s->fr = fr; return 0; }
    const int fresh = !s->atk || act != s->act || fr + 5.0f < s->fr;
    if (fresh) { seam = s->n > 0; ++s->n; }
    s->atk = 1; s->act = act; s->fr = fr;
    if (!fresh) return 0;
    const int was = s->d, dt = (int)(now - s->t); s->d = d; s->t = now;
    return !seam ? 0 : safe ? 2 : d > reach && (was - d) * 1000 < BO_CLOSING * dt;
}
#ifndef RX_PURE_ONLY
static int g_bo_on = 1, g_bo_cm = 450; static BoS g_bo[48]; static volatile LONG g_bo_n, g_bo_none;
static int SwBusy(uint64_t c);   // secondwind.h: he is in his second wind (or counting down to it)
static int BoReach(uint32_t file) { return file == 0x5AB52298u ? g_bo_cm + 300 : g_bo_cm; }   // kusarigama: the chain
static void BoLoadIni(const char* ini) {
    g_bo_on = GetPrivateProfileIntA("GroupAI", "BreakOff", 1, ini) != 0; g_bo_cm = GaClampI((int)GetPrivateProfileIntA("GroupAI", "BreakOffCm", 450, ini), 250, 1500);
    Log("BREAKOFF %s: a human enemy ends his string of attacks when you are more than %d cm away and comes after you", g_bo_on ? "on" : "off", g_bo_cm);
}
static BoS* BoSlot(uint64_t c) { int fr = -1; for (int i = 0; i < 48; ++i) { if (g_bo[i].chr == c) return &g_bo[i]; if (fr < 0 && !g_bo[i].chr) fr = i; } if (fr < 0) return 0; memset(&g_bo[fr], 0, sizeof g_bo[fr]); g_bo[fr].chr = c; return &g_bo[fr]; }
static int BoGrab(int f, uint32_t id) { return SqFind(SQ_B_GRAB, f, id) != 0 || GiIsInit(f, id); }
static int BoDmFront(const DmRow* r, void* c) { return r->dir == 0 && RpnDmOk(r, c); }
static uint32_t BoDash(uint64_t c, int f, uint32_t act) {   // his own dodge towards you, in the stance he is in
    if (f < 0 || f >= RX_NFILES) return 0; const DmRow* r = &kDm[kDmOff[f]]; const int n = kDmOff[f + 1] - kDmOff[f]; int b = -1; uint32_t bd = ~0u;
    for (int i = 0; i < n; ++i) { if (!BoDmFront(&r[i], &c)) continue; const uint32_t d = act > r[i].id ? act - r[i].id : r[i].id - act; if (d < bd) { bd = d; b = i; } }
    return b >= 0 ? r[b].id : 0;
}
static uint32_t BoBack(uint64_t c, int f, uint32_t act) {   // a step back, else to a side, else the dodge everybody has (27 of the 92 human files list none of their own)
    if (f < 0 || f >= RX_NFILES) return 0; const DmRow* r = &kDm[kDmOff[f]]; const int n = kDmOff[f + 1] - kDmOff[f]; int b = -1; uint32_t bd = ~0u;
    for (int i = 0; i < n; ++i) { if (!r[i].dir || !RpnDmOk(&r[i], &c)) continue; const uint32_t d = (act > r[i].id ? act - r[i].id : r[i].id - act) + (r[i].dir == 1 ? 0u : 0x10000u); if (d < bd) { bd = d; b = i; } }
    return b >= 0 ? r[b].id : RpnDodgePick(c, f, RxRand(&g_sq_rng));
}
static __attribute__((noinline)) void BoTick(void) {
    if (!g_bo_on || !g_ga_enable || !g_rx_ready) return; const uint64_t now = GetTickCount64(), me = PlayerChar(); static uint64_t last; if (now == last || !me) return; last = now;
    uint64_t list[RX_LIST_GUARD]; const int n = RxNear(list, RX_LIST_GUARD, me, 2500); const DWORD now32 = (DWORD)now;
    for (int k = 0; k < 48; ++k) if (g_bo[k].chr) { int in = 0; for (int i = 0; i < n && !in; ++i) in = list[i] == g_bo[k].chr; if (!in) g_bo[k].chr = 0; }
    for (int i = 0; i < n; ++i) {
        const uint64_t c = list[i]; if (!RxAliveEnemy(c, me)) continue; const int d = RxDist(c, me); if (d < 0 || d > 2500) continue;
        const uint64_t ctrl = RxCtrl(c), row = ctrl ? RxRow(ctrl) : 0; if (!row) continue; const int f = RxFileOf(c, row, now32);
        if (f < 0 || f >= RX_NFILES || !(kSqFlags[f] & SQF_HUMAN) || GaShoots(f, d) || SwBusy(c) || RxHandsOffFile(f) || GaLeftAlone(GaLookup(g_ga_tc, c)) || RxSkip(c, now32)) continue;
        uint16_t mo = 0; float fr = 0; int lastF = 0; RxRd16(row + 0x20, &mo); RxRdF(ctrl + 0x78, &fr); const uint32_t act = ActIdOf(ctrl); BoS* s = BoSlot(c); if (!s || act == 0xFFFFFFFFu) continue;
        const int cut = BoStep(s, act, GaIsAttack(f, act, mo, &lastF), fr, d, BoReach(kRxFileKey[f]), g_if_hold != 0, now);
        if (!cut || (cut == 1 && now < s->cd) || !GaAtYou(c, me) || (cut == 1 && FrcOwned(c, FRC_PRI_SQUAD, now32)) || BoGrab(f, act)) continue;
        if (cut == 2) {   // nothing can hit you: he does not go on striking at the air, he steps back and waits (user 2026-12-26 22:06)
            const uint32_t b = BoBack(c, f, act); if (!b || !RxForce(c, b, "iframe", 0)) continue; FrcClaim(c, FRC_PRI_SQUAD, now32); s->n = 0; s->cd = now + 500;
            static int nl; if (nl < 100) { ++nl; Log("IFRAME enemy %p (file %08X): his string ends after act 0x%X, nothing can hit you now -> step back 0x%X", (void*)c, kRxFileKey[f], act, b); } continue; }
        uint32_t id = d <= 1100 && !g_if_safe ? SqChooseLearned(&g_rx_lt, f, d, g_rx_tol, &g_sq_rng) : 0; const char* how = "an attack for that distance";
        if (id) { const int m = RpnOwnMotion(c, id); if (id == act || m <= 0 || RxEngineMotion(m) || RxIsReact(m) || BoGrab(f, id)) id = 0; }   // a real, ordinary attack of his own table, never a grab
        int ok = id && RxForce(c, id, "breakoff", 0);
        if (!ok) { id = BoDash(c, f, act); how = "a dash towards you"; ok = id && RxForce(c, id, "breakoff", 0); }
        s->cd = now + (ok ? 1500 : 500); if (!ok) { InterlockedIncrement(&g_bo_none); static int nn; if (nn < 40) { ++nn; Log("BREAKOFF enemy %p (file %08X) strings attacks at %d cm, you are out of reach: no move of his covers it (act 0x%X, motion %u)", (void*)c, kRxFileKey[f], d, act, mo); } continue; }
        FrcClaim(c, FRC_PRI_SQUAD, now32); s->n = 0; InterlockedIncrement(&g_bo_n);
        InterlockedExchange64(&g_ga_call_t, (LONG64)now); InterlockedExchange64(&g_ga_call_c, (LONG64)c);   // his attack countdown is over: he comes at once
        static int nl; if (nl < 300) { ++nl; Log("BREAKOFF enemy %p%s (file %08X): string cut after act 0x%X (motion %u), you are %d cm away -> 0x%X, %s (%ld so far)", (void*)c, DaIsBoss(c) ? " BOSS" : "", kRxFileKey[f], act, mo, d, id, how, g_bo_n); }
    }
}
#endif
