// present_drive.h - runs the real present.c in the fake game (included after it): where its reads of the game go, its install thread,
// and what a test thread cannot be. Knows nothing of present_world.h, because tools/present_golden/tool_tu.c is a TU of its own.
#pragma once

static uint8_t g_dGame[0x700], g_dGfx[0x7800];
static uint8_t *g_dGamePtr = g_dGame, *g_dGfxPtr = g_dGfx;
static PrPresentFn g_dDirect;

static void DriveInit(uintptr_t exe_lo, uintptr_t exe_hi, void* dxgi_present) {
    ClockInit();
    g_exe.lo = exe_lo;
    g_exe.hi = exe_hi;
    g_framesOff = 0x618;
    g_chainOff = 0x7730;
    g_gfxPtr = &g_dGfxPtr;
    g_dDirect = (PrPresentFn)dxgi_present;
    PrSiteAttach("Present");
    PrSiteDelivers(SITE_STAGES | N3PR_ST_SUBMIT);
}
static void DriveInstall(int known) {
    g_gamePtr = known ? &g_dGamePtr : NULL;  // an unknown game: the patterns find nothing in this program
    for (int32_t i = 0; i < g_frTab.n; ++i) g_fr[i].told = 0;  // the script installs five times, the tool does it once
    InstallThread(NULL);
    g_realPresent = g_dDirect;  // otherwise read from dxgi.dll on disk
}
static void DriveTicks(uint32_t n) { memcpy(g_dGame + g_framesOff, &n, 4); }
static void DriveChain(void* sc) { memcpy(g_dGfx + g_chainOff, &sc, 8); }
static void DriveForeign(void) {  // this thread has no game code on its stack (a test thread always has)
    t_thr.known = 1;
    t_thr.role = N3PR_FF_FOREIGN;
}
