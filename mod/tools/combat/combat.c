// combat.c - Nioh3Combat.dll, the Combat tool (tools plan 3.3, batch A1; spec tools/README-tools.md; ABI shared/abi/combat_abi.h).
// Hidden: loaded by the loader from Mods\Tools\Combat\ (manifest Tool=1) before the mods, never on the Mods page, never unloaded.
// One owner per game site: HP damage 329890, Ki damage 329E9D, attacker getter 325F40, ComputeMotionSpeed 134E68, the boss Ki bar
// draw 1D220C1 / 1CD7CD. Each site is found by byte pattern (Grva, rvas_gen.h) on any game version, its bytes checked, claimed in
// Core's hook ledger (hook_claim) and patched chain-correctly (hookchain.h); a miss or a refused claim leaves its caps bit clear.
// Parts: combat_calc.h (pure, tests/), combat_hits.h (HP / Ki hits), combat_speed.h (motion speed), combat_bosses.h (the boss list), combat_rush.h (Boss Rush
// modifiers: speed events, health / real level, damage, momentum, move cancelling), combat_kibar.h (boss Ki bar colours),
// combat_level.h (the endless run: levels, elite rules).
// Users bind the "combat" service (svc_get), acquire it while they need it; at 0 references every detour passes straight through.
#pragma clang diagnostic ignored "-Wunused-function"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "../../common/gamerva.h"
#include "../../common/code_wait.h"
#include "../../shared/hookchain.h"
#define N3_LOG_NAME "Nioh3Combat"
#include "../../common/mod_base.h"
#include "../../common/ini_watch.h"  // Nioh3Combat.ini, read by the log thread
#include "../../common/game_read.h"
#include "../../common/game_readers.h"
#include "../../common/game_time.h"
#include "../../common/dlc_read.h"  // N3MissionRec / N3DlRd: the one mission-record reader (shared with Training, Boss Rematch, the Bosses tool)
#include "../../shared/pattern_skip.h"
#include "../../shared/n3modules.h"
#include "../../n3engine/src/core_api.h"
#include "../../shared/start_line.h"
#include "../../shared/abi/n3svc.h"
#include "../../shared/abi/combat_abi.h"
#include "../../shared/abi/bossrush_abi.h"  // N3CTX_RUSH_MOVE_CANCEL
#include "../../common/boss_spawn.h"  // ActorHp, ActorInTable
static int InSp(uint64_t a) { (void)a; return 0; }  // boss_hud_read.h: the tool spawns nothing
#include "../../common/boss_hud_read.h"  // KbCollectHud (the bosses on the native boss HUD), MsRead, NativeSlotActorChr
#include "combat_calc.h"
#include "combat_judge_calc.h"

static const Nioh3CoreApi* g_core;
static N3CbTable g_cb;                 // every user callback (combat_calc.h)
static SRWLOCK g_cb_lock = SRWLOCK_INIT;  // writers only; the hot paths read the table without a lock (handle written last)
static volatile LONG g_cb_refs = 1;   // Core's reference total (svc_watch); stays 1 with no v4 Core (then a user binds the export)
static volatile LONG g_cb_caps;       // N3CB_CAP_* in so far
static volatile LONG g_cb_ready, g_cb_pending;  // the game code is decrypted (CbReadyThread); hooks asked before that
// A site goes in only after the ledger says it is ours. No v4 Core = no ledger: the tool still patches (chain-correct).
static int CbClaim(uintptr_t site, uint32_t len, const char* what) {
    if (!NIOH3_CORE_HAS_V4(g_core) || !g_core->hook_claim) return 1;
    if (g_core->hook_claim(site, len, "Combat")) return 1;
    const char* o = g_core->hook_owner ? g_core->hook_owner(site) : 0;
    Log("COMBAT %s: site +%llX is claimed by %s: not patched (that owner's service has it)", what, (unsigned long long)(site - B), o ? o : "another module");
    return 0;
}
static uint8_t* CbNear(void* site) { return HcNearPage((const uint8_t*)site, 0x1000); }
// the stub that puts r13 (the hit) into argument reg (r9 = 0xCD, r8 = 0xC5) and jumps to the detour
static uint8_t* CbHitStub(uint8_t* site, uint8_t modrm, void* detour) {
    uint8_t* s = CbNear(site); if (!s) return 0;
    uint8_t* p = s; *p++ = 0x4D; *p++ = 0x8B; *p++ = modrm;
    *p++ = 0x48; *p++ = 0xB8; memcpy(p, &detour, 8); p += 8; *p++ = 0xFF; *p++ = 0xE0;
    FlushInstructionCache(GetCurrentProcess(), s, 16);
    return s;
}
static int CbActive(void) { return g_cb_refs > 0; }

#include "combat_hits.h"
#include "combat_speed.h"
#include "combat_kibar.h"
#define DC_CLAIM(site, len, what) CbClaim((uintptr_t)(site), (len), (what))
#include "combat_decide.h"  // the boss decide frame (moved from Enemy AI): one hook, Boss Rush move cancelling + AttackRecoveryPct
#include "combat_rush.h"
#include "combat_kistate.h"  // what the fight is doing, for the heat on the Ki bar
#include "combat_level.h"    // the endless run: one level per room, elite rules (ABI v6 run_*)
#include "combat_mind.h"     // how a run's enemies are to think, passed on (service "runmind")
#include "combat_turns_hook.h"  // how many of them attack at the same time (v8 run_attackers)
#include "combat_bosses.h"  // the boss list (v3 boss_list): Bosses tool + this tool's targets
#include "../../shared/n3abort.h"

// ---- the service ----
static uint32_t CbCapsNow(void) { return (uint32_t)g_cb_caps | N3CB_CAP_FEEL | (g_ea_state == 1 ? N3CB_CAP_DECIDE : 0); }
// The game's code is SteamStub-encrypted until it starts: no site is resolved (Grva caches a miss for good) before CbReadyThread saw
// it decrypted. A want that comes earlier is kept and installed right after.

static uint32_t CbHooksWant(uint32_t caps, const char* why) {
    if (!g_cb_ready) {
        const LONG had = InterlockedOr(&g_cb_pending, (LONG)caps);
        if (caps & ~(uint32_t)had) Log("COMBAT: hooks %02X asked by %s before the game code is decrypted: installed when it is", (unsigned)caps, why ? why : "?");
        return CbCapsNow() | N3CB_CAP_PENDING;
    }
    if (caps & (N3CB_CAP_HP | N3CB_CAP_ATTACKER)) CbHpInstall(why);
    if (caps & N3CB_CAP_JUDGE) CbJudgeInstall(why);
    if (caps & N3CB_CAP_KI) CbKiInstall(why);
    if (caps & N3CB_CAP_SPEED) CbSpdInstall(why);
    if (caps & N3CB_CAP_KIBAR) CbKibarInstall(why);
    if (caps & N3CB_CAP_RELEVEL) RlInitWrite();
    if (caps & N3CB_CAP_RUN) RnReady();
    return CbCapsNow();
}
static int CbAddLocked(int kind, int stage, int order, void* fn, void* fn2, void* ctx, volatile long* gate, const char* owner) {
    AcquireSRWLockExclusive(&g_cb_lock);
    const int h = N3CbAdd(&g_cb, kind, stage, order, fn, fn2, ctx, gate, owner);
    ReleaseSRWLockExclusive(&g_cb_lock);
    static const char* const kind_name[] = {"?", "HP hit", "Ki hit", "speed", "targets", "Ki bar"};
    Log("COMBAT user %s: %s stage %d order %d -> %s", owner ? owner : "?", kind_name[kind >= 1 && kind <= 5 ? kind : 0], stage, order, h ? "added" : "REFUSED");
    return h;
}
static int CbHpAdd(int stage, int order, N3CbHpFn fn, void* ctx, volatile long* gate, const char* owner) { return CbAddLocked(N3CB_KIND_HP, stage, order, (void*)fn, 0, ctx, gate, owner); }
static int CbKiAdd(int stage, int order, N3CbKiFn fn, void* ctx, volatile long* gate, const char* owner) { return CbAddLocked(N3CB_KIND_KI, stage, order, (void*)fn, 0, ctx, gate, owner); }
static int CbSpeedAdd(int order, N3CbSpeedFn fn, void* ctx, volatile long* gate, const char* owner) { return CbAddLocked(N3CB_KIND_SPEED, 0, order, (void*)fn, 0, ctx, gate, owner); }
static int CbTargetsAdd(N3CbTargetsFn fn, void* ctx, volatile long* gate, const char* owner) { return CbAddLocked(N3CB_KIND_TARGETS, 0, 0, (void*)fn, 0, ctx, gate, owner); }
static int CbKibarAdd(int order, N3CbWalkFn want, N3CbQuadFn quad, void* ctx, volatile long* gate, const char* owner) {
    return quad ? CbAddLocked(N3CB_KIND_KIBAR, 0, order, (void*)(want ? want : 0), (void*)quad, ctx, gate, owner) : 0;
}
static void CbRemove(int handle) {
    AcquireSRWLockExclusive(&g_cb_lock);
    const int ok = N3CbRemove(&g_cb, handle);
    ReleaseSRWLockExclusive(&g_cb_lock);
    if (ok) Log("COMBAT user handle %d removed", handle);
}

#include "combat_foe.h"
static int CbFightRound(const char* owner, const char* why) {  // v7
    static volatile LONG n;
    const LONG k = InterlockedIncrement(&n);
    if (NIOH3_CORE_HAS_V4(g_core) && g_core->ctx_set) g_core->ctx_set(N3CTX_FIGHT_ROUND, k);
    Log("COMBAT: the fight starts again, round count %ld (%s: %s)", k, owner ? owner : "?", why ? why : "?");
    return (int)k;
}
static const N3CombatApi g_api = {
    N3_SVC_HDR(N3CombatApi, N3_COMBAT_VERSION), 0, 0,
    CbCapsNow, CbHooksWant,
    CbHpAdd, CbKiAdd, CbSpeedAdd, CbTargetsAdd, CbKibarAdd, CbRemove,
    CbAttackerPub,
    CbModsSet, CbModsInfo, CbKibarTint, CbDecideState,
    CbKiRowSeen, CbKiFillIs, CbKiStripIs, CbKiFillTint, CbQuadPaint, CbKiStripsSet,
    CbDecideInstall, CbDecideBosses, CbDecideStateRaw,
    CbBossList,
    N3RnPlan, CbRunSet, CbRunFoe, CbRunInfo, CbRunRule,
    CbFightRound,
    CbRunAttackers,
    CbHumanSet, CbHuman, CbKiFloorsSet, CbKiFloor,
};
// Old Core (no v4) or a user that cannot reach Core: the same table by name.
__declspec(dllexport) const N3CombatApi* Nioh3Combat_GetApi(void) { return &g_api; }

static void CbWatch(void* ctx, int refs) {
    (void)ctx;
    const LONG was = InterlockedExchange(&g_cb_refs, refs);
    if ((was > 0) != (refs > 0)) Log("COMBAT: %d user reference(s): %s", refs, refs > 0 ? "on" : "idle (every detour passes straight through)");
}
// Nioh3Combat.ini next to the DLL (not shipped): switches for measuring, taken live.
static void CbIniRead(const char* ini) {
    const LONG v = GetPrivateProfileIntA("Perf", "KiBarFastWalk", 1, ini) != 0;
    CbRunIni(ini);
    if (InterlockedExchange(&g_kb_fast, v) != v) Log("COMBAT Ki bar: KiBarFastWalk %ld", v);
}
static IniWatch g_cb_ini = {.read = CbIniRead, .every = 250};
static void CbIniWork(void) { IniWatchPoll(&g_cb_ini); CbTuneWork(); }
static void CbTickFn(void* ctx) { (void)ctx; LogAlsoHere(); __try { CbRunTick(); CbRushTick(); CbBossListTick(GetTickCount()); } __except (EXCEPTION_EXECUTE_HANDLER) { static int once; if (!once++) Log("COMBAT tick exception %08lX", GetExceptionCode()); } }

static DWORD WINAPI CbReadyThread(LPVOID p) {
    (void)p;
    GrWaitCode("COMBAT");  // an address looked up while the game's code is still packed stays lost
    GrVerify();
    CbAtkCheck();
    InterlockedExchange(&g_cb_ready, 1);
    const LONG want = InterlockedExchange(&g_cb_pending, 0);
    if (want) CbHooksWant((uint32_t)want, "users that asked early");
    if (InterlockedExchange(&g_dc_pending, 0)) EaInstall((int)g_dc_base);
    return 0;
}

__declspec(dllexport) int Nioh3Mod_Init(const Nioh3CoreApi* api) {
    N3_START_LOG(Log, api);
    N3Abort_Install(api, "Combat", Log);
    g_core = api;
    g_dc_extra = CbDcTarget;
    { HANDLE t = CreateThread(0, 0, CbReadyThread, 0, 0, 0); if (t) CloseHandle(t); }
    if (!NIOH3_CORE_HAS_V4(api)) { Log("COMBAT: Core without the v4 tool registry: the table is only reachable as Nioh3Combat_GetApi, no tick (Boss Rush modifiers off)"); return 1; }
    const int pub = api->svc_publish(N3_COMBAT_SVC, N3_COMBAT_VERSION, &g_api, (uint32_t)sizeof g_api, "Combat");
    if (!api->svc_publish(N3_RUNMIND_SVC, N3_RUNMIND_VERSION, &g_mn_api, (uint32_t)sizeof g_mn_api, "Combat")) Log("COMBAT: service \"%s\" REFUSED", N3_RUNMIND_SVC);
    if (api->svc_watch) api->svc_watch(N3_COMBAT_SVC, CbWatch, 0, "Combat");
    const int t = api->tick_add ? api->tick_add(100, CbTickFn, 0, 0, "Combat") : 0;
    Log("COMBAT: service \"%s\" v%d %s (%u bytes), tick %s; hooks go in when a user asks", N3_COMBAT_SVC, N3_COMBAT_VERSION,
        pub ? "published" : "REFUSED (another owner holds the name)", (unsigned)sizeof g_api, t ? "on" : "REFUSED");
    return 1;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID x) {
    (void)x;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        InitializeCriticalSection(&g_logcs);
        B = (uintptr_t)GetModuleHandleA(0);
        GetModuleFileNameA(h, g_dir, sizeof g_dir);
        { char* s = strrchr(g_dir, '\\'); if (s) *s = 0; }
        LogStart();
        { char ini[MAX_PATH]; snprintf(ini, sizeof ini, "%s\\Nioh3Combat.ini", g_dir); IniWatchFile(&g_cb_ini, ini); LogAlso(CbIniWork); snprintf(ini, sizeof ini, "%s\\Nioh3Combat_tune.txt", g_dir); IniWatchFile(&g_tune_ini, ini); }
        g_gr_mod = "Combat";
        GrInit(B, Log);
        Log("Nioh3Combat loaded, base %p, folder %s", (void*)B, g_dir);
    } else if (reason == DLL_PROCESS_DETACH) {
        LogFlushAtDetach();
    }
    return TRUE;
}
