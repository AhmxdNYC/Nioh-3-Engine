// ew_hud.h - the three weapon slots on the screen: the game thread publishes what is in them (EwHudPublish), a thread of its own shows it
// (cf_hud.cpp). The thread is only there while the picture is switched on. Included by combatflow.c.
#ifndef N3_EW_HUD_H
#define N3_EW_HUD_H
#include <windows.h>
#include <string.h>
#include "../shared/abi/menustate_abi.h"
#include "../shared/abi/gamestate_abi.h"
#include "cf_hud.h"

static volatile LONG g_ewh_on = 1, g_ewh_style = EWH_STYLE_DIAMONDS, g_ewh_pos = EWH_POS_BR, g_ewh_ver;
static SRWLOCK g_ewh_lock = SRWLOCK_INIT, g_ewh_runLock = SRWLOCK_INIT;
static EwHudInput g_ewh_in;
static int g_ewh_running;  // under g_ewh_runLock

static void EwHudPublish(const EwHudInput* in) {
    AcquireSRWLockExclusive(&g_ewh_lock);
    if (memcmp(&g_ewh_in, in, sizeof g_ewh_in) != 0) { g_ewh_in = *in; InterlockedIncrement(&g_ewh_ver); }
    ReleaseSRWLockExclusive(&g_ewh_lock);
}
static void EwHudClear(void) { EwHudInput z; memset(&z, 0, sizeof z); EwHudPublish(&z); }
static int EwHudWant(void) { return MtModOn() && g_ew_on && g_ewh_on; }

static DWORD WINAPI EwHudThread(LPVOID p) {
    LONG seen = -1, look = -1;
    int held = 0;
    (void)p;
    for (;;) {
        MSG msg;
        while (PeekMessageW(&msg, 0, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
        if (!EwHudWant()) {
            CfHudDrop();
            if (held) { g_mt_core->svc_release(N3_GAMESTATE_SVC, CF_MOD); held = 0; }
            AcquireSRWLockExclusive(&g_ewh_runLock);
            const int off = !EwHudWant();  // switched on again meanwhile: stay
            if (off) g_ewh_running = 0;
            ReleaseSRWLockExclusive(&g_ewh_runLock);
            if (off) return 0;
        }
        CfHudLinks l = {MtSvc(N3_OVERLAY_SVC, 1), MtSvc(N3_MENUSTATE_SVC, 1), MtSvc(N3_GAMESTATE_SVC, 1), Log};
        if (l.gameState && !held) { g_mt_core->svc_acquire(N3_GAMESTATE_SVC, CF_MOD); held = 1; }
        EwHudInput in; EwHudModel m;
        const LONG ver = g_ewh_ver, how = g_ewh_style * 8 + g_ewh_pos;
        AcquireSRWLockShared(&g_ewh_lock); in = g_ewh_in; ReleaseSRWLockShared(&g_ewh_lock);
        in.hudStyle = (int)g_ewh_style;
        EwHudBuild(&in, &m);
        CfHudShow(&l, in.valid ? &m : 0, (int)g_ewh_pos, ver != seen || how != look);
        seen = ver; look = how;
        Sleep(40);
    }
}
static void EwHudRun(void) {  // tick: the thread, while it is wanted
    if (g_ewh_running || !EwHudWant()) return;
    AcquireSRWLockExclusive(&g_ewh_runLock);
    if (!g_ewh_running) {
        HANDLE t = CreateThread(0, 0, EwHudThread, 0, 0, 0);
        g_ewh_running = t != 0;
        if (t) CloseHandle(t);
    }
    ReleaseSRWLockExclusive(&g_ewh_runLock);
}
#endif
