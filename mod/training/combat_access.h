// Training side of the Combat tool (tools/combat, Nioh3Combat.dll, service "combat"). Included once from training.c after aggro_decl.h.
// The fight hooks (HP damage 329890, Ki damage 329E9D, attacker getter 325F40, ComputeMotionSpeed 134E68, boss Ki bar 1D220C1 / 1CD7CD)
// and the Boss Rush modifiers moved there; Training registers its users (TrRegisterCombat, training_pump.h) and asks for the hooks it
// needs (TcbWant). Without the tool every Training feature that rode on those hooks logs one line and stays off; nothing else changes.
// The old Nioh3Training_Rush* exports stay one release as thin forwarders (an older Boss Rematch binds them by name).
#ifndef N3_TR_COMBAT_ACCESS_H
#define N3_TR_COMBAT_ACCESS_H
#include "../n3engine/src/core_api.h"
#include "../shared/abi/n3svc.h"
#include "../shared/abi/combat_abi.h"
#include "../shared/n3modules.h"

static const Nioh3CoreApi* g_tcb_core;
static const N3CombatApi* volatile g_tcb;
static void TrRegisterCombat(const N3CombatApi* t);  // training_pump.h: Training's users, once at the bind
static volatile LONG g_tcb_acq, g_tcb_miss;
static const Nioh3CoreApi* TcbCore(void) {
    if (g_tcb_core) return g_tcb_core;
    HMODULE c = GetModuleHandleW(L"Core.dll");
    Nioh3Core_GetApi_t get = c ? (Nioh3Core_GetApi_t)GetProcAddress(c, "Nioh3Core_GetApi") : NULL;
    const Nioh3CoreApi* a = get ? get(NIOH3_CORE_API_VERSION) : NULL;
    if (NIOH3_CORE_HAS_V4(a)) g_tcb_core = a;
    return g_tcb_core;
}
// The Combat table: Core's service registry first, else the tool's export (no v4 Core). NULL = the tool is not loaded.
static const N3CombatApi* Tcb(void) {
    if (g_tcb) return g_tcb;
    const N3CombatApi* t = NULL;
    const Nioh3CoreApi* c = TcbCore();
    if (c && c->svc_get) { uint32_t sz = 0; t = (const N3CombatApi*)c->svc_get(N3_COMBAT_SVC, N3_COMBAT_VERSION, &sz); if (t && sz < sizeof(N3CombatApi)) t = NULL; }
    if (!t) {
        HMODULE m = N3ModA("Nioh3Combat");
        const N3CombatApi* (*get)(void) = m ? (const N3CombatApi* (*)(void))GetProcAddress(m, "Nioh3Combat_GetApi") : NULL;
        t = get ? get() : NULL;
    }
    if (!t || t->hdr.size < sizeof(N3CombatApi) || t->hdr.version < N3_COMBAT_VERSION) {
        if (!InterlockedExchange(&g_tcb_miss, 1)) Log("Combat tool: not loaded (Mods\\Tools\\Combat): damage multipliers, Ki damage, boss / player speed and the gold Ki bar stay off");
        return NULL;
    }
    static volatile LONG s_reg;
    g_tcb = t;  // before the users exist: they read g_tcb (the Ki bar paint helpers)
    if (InterlockedCompareExchange(&s_reg, 1, 0) == 0) TrRegisterCombat(t);
    if (!InterlockedExchange(&g_tcb_acq, 1) && c && c->svc_acquire) c->svc_acquire(N3_COMBAT_SVC, "Training");  // Training's users keep the hooks live
    Log("Combat tool: bound (%s, caps %#x)", c && c->svc_get ? "Core service" : "export", t->caps_now ? t->caps_now() : 0u);
    return t;
}
// Ask the tool for hooks; returns the caps resolved now (0 = no tool). The tool may still wait for the game code: N3CB_CAP_ATTACKER
// is reported once it checked the code, so "ATTACKER missing" = ask again later.
static uint32_t TcbWant(uint32_t caps, const char* why) {
    const N3CombatApi* t = Tcb();
    return t && t->hooks_want ? t->hooks_want(caps, why) : 0u;
}
// Training's live gate: off = Training's users stand down (Core's per-module flag; NULL without a v4 Core = always on).
static volatile long* TcbGate(void) {
    const Nioh3CoreApi* c = TcbCore();
    return c && c->mod_flag ? c->mod_flag("Training") : NULL;
}
static int TrModOn(void) {  // 0 = switched off on the Mods page: what Training's own ticks do to the fight stops too
    static volatile long* volatile gate;
    if (!gate) gate = TcbGate();
    return !gate || *gate != 0;
}
// Fight Context: values Training publishes for the tool (training.frozen).
static void TcbCtx(const char* key, int64_t v) {
    const Nioh3CoreApi* c = TcbCore();
    if (c && c->ctx_set) c->ctx_set(key, v);
}

// ---- thin forwarders for one release (the Boss Rush menu binds them by name; the tool owns the logic) ----
__declspec(dllexport) int Nioh3Training_RushSet(const N3RushCfg* cfg) {
    const N3CombatApi* t = Tcb();
    return t && t->mods_set ? t->mods_set("BossRush", cfg) : 0;
}
__declspec(dllexport) int Nioh3Training_RushInfo(int* pct, int* kind) {
    const N3CombatApi* t = Tcb();
    if (t && t->mods_info) return t->mods_info(pct, kind);
    if (pct) *pct = 100;
    if (kind) *kind = N3R_NONE;
    return 0;
}
// on = -1 asks, 0 / 1 sets now and saves [BossAI] RushKiBarColors (the Boss Rush page row). The tool paints; Training keeps the key.
static char g_tcb_rk_ini[MAX_PATH];
__declspec(dllexport) int Nioh3Training_RushKiColors(int on) {
    const N3CombatApi* t = Tcb();
    if ((on == 0 || on == 1) && g_tcb_rk_ini[0]) { WritePrivateProfileStringA("BossAI", "RushKiBarColors", on ? "1" : "0", g_tcb_rk_ini); Log("RUSHKI: RushKiBarColors %d (menu, saved)", on); }
    return t && t->kibar_tint ? t->kibar_tint("Training", on) : -1;
}
// -1 no Combat tool (or its hook owner is not loaded), 0 its decide-frame hook is not in, 1 live
__declspec(dllexport) int Nioh3Training_RushMoveCancelState(void) {
    const N3CombatApi* t = Tcb();
    return t && t->move_cancel_state ? t->move_cancel_state() : -1;
}
#endif
