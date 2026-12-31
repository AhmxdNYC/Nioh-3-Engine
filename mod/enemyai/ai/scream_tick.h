// scream_tick.h - scream.h in the game. After AreaPunish, before SlotTick.
#pragma once
#include "scream.h"
static int g_sx_on = 1, g_sx_delay = 180, g_sx_rest = 6000; static SxState g_sx; static volatile LONG g_sx_n[4];   // screams that got you, hits forced, called instead, nobody in time
static void SxLoadIni(const char* ini) {
    g_sx_on = GetPrivateProfileIntA("Scream", "Enable", 1, ini) != 0; g_sx_delay = EcClamp((int)GetPrivateProfileIntA("Scream", "DelayMs", 180, ini), 0, 1000); g_sx_rest = EcClamp((int)GetPrivateProfileIntA("Scream", "RestMs", 6000, ini), 0, 60000);
    Log("SCREAM ini: Enable %d: when a scream (Ubume, Yamabiko) holds you, one of the others hits you %d ms later, at most once in %d ms", g_sx_on, g_sx_delay, g_sx_rest); }
static __attribute__((noinline)) void SxTick(void) {
    static uint64_t from; static int called; if (!g_sx_on || !g_ga_enable || !g_rx_ready || !g_am_state) { g_sx.t = 0; return; }
    const uint64_t me = PlayerChar(), row = me ? RxRow(RxCtrl(me)) : 0; const ULONGLONG now = GetTickCount64(); const DWORD now32 = (DWORD)now; uint16_t mo = 0; if (!row || !RxRd16(row + 0x20, &mo)) { g_sx.t = 0; return; }
    const int react = SuMotion(mo) && mo / 100 != 302; if (!react && !g_sx.held) return;   // 302xx: you are dying
    uint64_t l[RX_LIST_GUARD]; int n = 0, scream = 0; if (react) { n = RxNear(l, RX_LIST_GUARD, me, 1200); }
    if (react && !g_sx.held) for (int i = 0; i < n && !scream; ++i) { if (!RxAliveEnemy(l[i], me)) continue; const uint64_t ct = RxCtrl(l[i]), r = RxRow(ct); const int f = r ? RxFileOf(l[i], r, now32) : -1; if (f < 0 || !SxFile(kRxFileKey[f])) continue;
        float fr = 0; RxRdF(ct + 0x78, &fr); const int d = RxDist(l[i], me); if (d >= 0 && d <= SX_NEAR && SxIs(kRxFileKey[f], ActIdOf(ct), fr)) { scream = 1; from = l[i]; } }
    const uint64_t t0 = g_sx.t; const int st = SxStep(&g_sx, scream, react, now, g_sx_delay, g_sx_rest);
    if (st == SX_GOT) { called = 0; InterlockedIncrement(&g_sx_n[0]); } if (t0 && !g_sx.t) { InterlockedIncrement(&g_sx_n[3]); static int nl; if (nl++ < 200) Log("SCREAM over after %d ms: %s", (int)(now - t0), called ? "somebody was called, you were free before he came" : "nobody could come"); }
    if (st != SX_GO || g_su_on || g_if_safe) return;
    uint64_t best = 0, far_ = 0; uint32_t id = 0; int bs = -1, bd = 0, fd = 1 << 30, live = 0;
    for (int i = 0; i < n; ++i) { const uint64_t c = l[i]; if (c == from || !RxAliveEnemy(c, me) || !RxAware(c, now32) || RxSkip(c, now32)) continue; const uint64_t r = RxRow(RxCtrl(c)); const int f = r ? RxFileOf(c, r, now32) : -1, d = RxDist(c, me); if (f < 0 || d < 0 || RxHandsOffFile(f)) continue; ++live;
        const int s = RxStateOf(c, now32); if (s == RX_ST_BUSY && d < 420 && GaStateOf(c, f, r) == SL_ST_SWING) { SxDone(&g_sx, now); return; }   // his blow is on the way: that is enough
        if (s == RX_ST_REACT || s == RX_ST_BUSY || RxHandsOff(c) || GaLeftAlone(GaLookup(g_ga_tc, c)) || FrcOwned(c, FRC_PRI_PUNISH, now32) || !GaForceMay(c, 0, 0)) continue;
        const int front = StClassOf(StRoleOf(c, f, 0)) != ST_C_NATIVE; int how = 0; const uint32_t mv = d <= g_rx_range ? RxChooseMove(&g_rx_lt, f, d, g_rx_reach, g_rx_tol, &g_rx_rng, &how) : 0;
        if (mv) { const int q = front * 2000 + 1500 - d; if (q > bs) { bs = q; best = c; id = mv; bd = d; } } else if (front && d < fd) { fd = d; far_ = c; } }
    if (best) { float p[4]; if (PlayerPos(p)) FkTurnTo(best, p[0], p[2]); if (RxForce(best, id, "scream", 0)) { FrcClaim(best, FRC_PRI_PUNISH, now32); InterlockedIncrement(&g_sx_n[1]); static int nl; if (nl++ < 200) Log("SCREAM it holds you: enemy %p at %d cm -> 0x%X, %d ms after it got you (%ld screams, %ld hits, %ld times nobody in time)", (void*)best, bd, id, (int)(now - g_sx.t), g_sx_n[0], g_sx_n[1], g_sx_n[3]); SxDone(&g_sx, now); return; } }
    if (far_ && !called) { called = 1; InterlockedIncrement(&g_sx_n[2]); InterlockedExchange64(&g_ga_call_t, (LONG64)now); InterlockedExchange64(&g_ga_call_c, (LONG64)far_); static int nl; if (nl++ < 200) Log("SCREAM it holds you: enemy %p is called from %d cm (%d of them near)", (void*)far_, fd, live); g_sx.rest = now; } }
