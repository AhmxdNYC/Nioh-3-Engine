// code_ready_test.cpp - the Trips tool sets its cross-world hooks, takes the game's per-frame call (without Core's tick) and decides what
// it can do once per start: only when all of the game's code is unpacked (shared/code_ready.h). Built by run_code_ready.py.
#include "../../../shared/tests/code_ready_image.h"
#include "../../../common/gamerva.h"
#include "../../../common/code_wait.h"
static void Log(const char* fmt, ...) {
    va_list a;
    va_start(a, fmt);
    LogV(fmt, a);
    va_end(a);
}
// ---- what the worker's lines use, made up: no Core tick, no Training
struct Core { int (*tick_add)(int, void (*)(void*), void*, volatile long*, const char*); };
static const Core* const g_core = nullptr;
#define NIOH3_CORE_HAS_V4(c) ((c) != nullptr)
#define HC_OK 1
static int g_tp_ticking = 0, g_th_on = 0;
static DWORD g_tp_cover_t0 = 0;
static uintptr_t B = 0;
static struct { uint32_t caps; } g_tp_api;
static int g_cfg_anchor, g_cfg_bossdist, g_cfg_coverrel, g_cfg_entry_ls, g_cfg_fade, g_cfg_fade_areawait, g_cfg_fade_areawait_x,
           g_cfg_fade_in, g_cfg_fade_max, g_cfg_fade_min, g_cfg_fade_out, g_cfg_fade_pwait, g_cfg_fade_stable, g_cfg_lsend,
           g_cfg_ownact, g_cfg_ownwait, g_cfg_rh_ls, g_tp_enable;
#define GetPrivateProfileIntA(section, key, dflt, ini) (dflt)
static void TpIniPath(char* p) { *p = 0; }
static uint32_t g_hook = 0;
static void TxLoadIni() { g_hook = Grva(0x3B3A28); }  // the tool's cross-world hooks look their places up at once
static void TpCoreTick(void*) {}
static void h_tp_pump() {}
static void TpPumpPublish(void*, uintptr_t) {}
static void TpCoverEnsure(int) {}
static void TpTableEnsure() {}
static void TgFoeFind() {} static void TgIni(const char*) {} static void TgHooks() {}  // trips_gate_test.c
static int RnLookBack() { return -1; } static void RnTestStart() {}  // trips_run_test.c: files only, no game address
static uint32_t g_glow = 0, g_floor = 0;
static void TbIni(const char*) {}  // the ini only
static void TbFind() { g_glow = Grva(0x4CB2D4); }      // the Return object's colour looks its places up once
static void TcaFind() { g_floor = Grva(0x47514D0); }   // the Carnage start searches the game's code once
static void RefillFind() {}  // trips_refill_test.c and player_refill_patterns_test.py
static int N3PumpChain(void*, void (*)(void*, uintptr_t), void*, uintptr_t* prev, int*, uint8_t**) { *prev = B; return HC_OK; }
static const uint32_t kPlace = 0x45B9E58, kNative = 0x1C1DF80;
static uint32_t TpCaps() { return (Grva(kPlace) ? 1u : 0u) | (Grva(kNative) ? 2u : 0u); }
#include "wait_helpers.inc"  // TpTickInstall

static const uint32_t kOld[] = {0x4745348, 0x4759910};  // (older versions waited for nothing)
static const uint32_t kNeed[] = {0x3B3A28, 0x56529C, kPlace, kNative, 0x4CB2D4, 0x47514D0};
#define FOUND_BY_MOD ((g_hook ? 1 : 0) + (g_tp_ticking ? 1 : 0) + (g_tp_api.caps & 1 ? 1 : 0) + (g_tp_api.caps & 2 ? 1 : 0) + (g_glow ? 1 : 0) + (g_floor ? 1 : 0))
#define FORGET (g_hook = 0, g_tp_ticking = 0, g_tp_api.caps = 0, g_glow = 0, g_floor = 0, B = g_base)
#include "../../../shared/tests/code_ready_gr.h"
