// trips_tip.h - the load tip page: answers its "press a button to continue" check. Part of trips.c, before trips_svc.h (moved from
// EngineFix's loading/autocont.*). The moment the game marks a load done and would accept the confirm press, the page's own check reads
// "pressed" and the page closes through the game's own close path, the same calls a real press makes. Nothing else changes.
//
// The tip page is UI menu slot 0x2B. Its per-frame tick TipPageLoadDoneTick 1CECB24 returns at once until the load-done byte
// [page+71Bh] is set (only the mission / load sequencer sets it), then calls TipPageConfirmCheck 1CECAE4:
//   if (ConfirmPressed 283950 && !GameMain+3Fh && !SystemMessageQueued) { close page; return 1; }
// The one patched range is that check's first call, E8 at 1CECAED, retargeted to a near thunk (trips_tip_calc.h). It answers for either
// of two reasons, kept apart:
//   - the player's switch (tip_skip, the Skip Load Prompt mod): one byte in the thunk page, off until that mod asks;
//   - a trip or Fight now is under its own loading cover: the overlay's tip_allowed(), asked at each check.
// Installed once for the process, whatever the switch says (the covers need it), and never taken out. Any build: every address by its byte
// pattern (rvas.json), then the code bytes; a byte that differs = nothing is written.
#pragma once
#include "trips_tip_calc.h"
enum { kTipCheck = 0x1CECAE4, kTipSite = 0x1CECAED, kTipTick = 0x1CECB24, kTipCallee = 0x283950 };
static const Nioh3CoreApi* g_core;  // set by Nioh3Mod_Init (trips_svc.h)
static struct {
    SRWLOCK lock;
    int want;                // the player's switch, kept before the page exists too
    volatile LONG state;     // N3TRIPS_TIP_*
    uint8_t* page;           // the thunk page, once the site calls it
    RUNTIME_FUNCTION fn;
} g_tt = {SRWLOCK_INIT};

// Called from the thunk on the game thread, once per frame while the tip page waits. Tables stay valid for the process.
static _Bool TtCovered(void) {
    static const N3OverlayApi* volatile s_ov;
    const N3OverlayApi* o = s_ov;
    if (!o) s_ov = o = (const N3OverlayApi*)N3SvcGet(g_core, N3_OVERLAY_SVC, 3);
    return N3_SVC_HAS(o, N3OverlayApi, tip_allowed) && o->tip_allowed && o->tip_allowed() != 0;
}
static int TtState(void) { return (int)g_tt.state; }
static int TtCount(void) { return g_tt.state == N3TRIPS_TIP_READY ? *(volatile LONG*)(g_tt.page + TT_COUNT) : 0; }
static int TtSkip(int on) {
    AcquireSRWLockExclusive(&g_tt.lock);
    const int changed = g_tt.want != (on != 0);
    g_tt.want = on != 0;
    if (g_tt.page) *(volatile uint8_t*)(g_tt.page + TT_SWITCH) = (uint8_t)g_tt.want;
    ReleaseSRWLockExclusive(&g_tt.lock);
    if (changed) Log("LOAD tip page: the player's skip is %s", on ? "ON" : "OFF");
    return g_tt.state != N3TRIPS_TIP_NONE;
}
static int TtFail(const char* why) {
    Log("LOAD tip page: not hooked (%s); the \"press a button\" prompt shows as in the plain game", why);
    PSkip_Off("Trips", "load tip page (press a button)", NULL);
    InterlockedExchange(&g_tt.state, N3TRIPS_TIP_NONE);
    return 0;
}
// The checks, the page and the patch. 1 = hooked. Every refusal leaves the game's code as it was.
static int TtInstall(void) {
    const uint32_t rCheck = Grva(kTipCheck), rSite = Grva(kTipSite), rTick = Grva(kTipTick), rCallee = Grva(kTipCallee);
    if (!rCheck || !rSite || !rTick || !rCallee || rSite != rCheck + TT_SITE_IN_CHECK) return TtFail("its code was not found on this game version");
    uint8_t* const site = (uint8_t*)(B + rSite);
    if (!TtStock((const uint8_t*)(B + rCheck), B + rCheck, (const uint8_t*)(B + rTick), B + rCallee)) return TtFail("its code bytes differ: another patch or game version");
    if (NIOH3_CORE_HAS_V4(g_core) && g_core->hook_claim && !g_core->hook_claim(B + Grva(0x1CECAED), 5, "Trips")) return TtFail("another mod owns this place in the game");
    uint8_t stock[5], call[5];
    memcpy(stock, site, 5);
    uint8_t* const t = HcNearPage(site, TT_PAGE);
    if (!t) return TtFail("no memory near the game's code");
    const size_t n = TtBuild(t, B + rCallee, (uint64_t)(uintptr_t)&TtCovered);
    memcpy(t + TT_UNWIND, kTtUnwind, sizeof kTtUnwind);
    g_tt.fn.BeginAddress = 0; g_tt.fn.EndAddress = (DWORD)n; g_tt.fn.UnwindData = TT_UNWIND;
    if (!RtlAddFunctionTable(&g_tt.fn, 1, (DWORD64)(uintptr_t)t)) { VirtualFree(t, 0, MEM_RELEASE); return TtFail("the unwind entry was refused"); }
    AcquireSRWLockExclusive(&g_tt.lock);
    t[TT_SWITCH] = (uint8_t)g_tt.want;
    FlushInstructionCache(GetCurrentProcess(), t, n);
    const int ok = HcRel32(site, (uintptr_t)t, 0xE8, call) && HcSwap(site, stock, call, 5) == HC_OK;
    if (ok) g_tt.page = t;
    ReleaseSRWLockExclusive(&g_tt.lock);
    if (!ok) { RtlDeleteFunctionTable(&g_tt.fn); VirtualFree(t, 0, MEM_RELEASE); return TtFail("the write was refused"); }
    InterlockedExchange(&g_tt.state, N3TRIPS_TIP_READY);
    Log("LOAD tip page: hooked at %X (the player's skip is %s; a trip's loading cover answers by itself)", rSite, g_tt.want ? "ON" : "OFF");
    return 1;
}
// Its own thread: the game's code can still be encrypted when the tool loads, so wait for it before any address is looked up (at most
// 60 s). Then one log line at the start of each burst of answered checks: normally one per load.
static DWORD WINAPI TtWorker(LPVOID p) {
    static const uint32_t kWait[] = {kTipCheck, kTipTick};
    (void)p;
    for (int i = 0; i < 240 && !GrCodeReady(kWait, 2); ++i) Sleep(250);
    if (!TtInstall()) return 0;
    LONG last = 0; int burst = 0, loads = 0;
    for (;;) {
        Sleep(500);
        const LONG c = TtCount();
        if (c != last && !burst) Log("LOAD tip page #%d: load done, answered its \"press a button\" check", ++loads);
        burst = c != last; last = c;
    }
}
static void TtStart(void) { HANDLE h = CreateThread(0, 0, TtWorker, 0, 0, 0); if (h) CloseHandle(h); }
