// Nioh3EnemyAI.dll (TASK #195909): the [BossAI] knobs (boss_ai_cd.h). Its own mod since 2.0.28: own ini, own Core tick, the Combat
// tool's boss list and decide-frame hook. No other mod calls it and it calls no other mod.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include "../n3engine/src/core_api.h"
#include "../shared/abi/n3svc.h"
#include "../shared/abi/combat_abi.h"  // the boss decide frame ([BossAI] AttackRecoveryPct) lives in the Combat tool
#include "../common/gamerva.h"
#include "../shared/hookchain.h"
#define N3_LOG_NAME "Nioh3EnemyAI"  // its own log, not the shared Nioh3Training.log name (2.0.28)
#include "../common/mod_base.h"
#include "../shared/n3modules.h"  // N3ModA: the Combat tool's DLL when the Core service is absent

// 2.0.28: Enemy AI is only the [BossAI] knobs. Training's boss aggro is Training's own code again (training/aggro.h): no host table,
// no attach, nothing shared with Training.
#include "../common/game_read.h"
#include "../common/game_readers.h"
#include "../shared/pattern_skip.h"

#include "boss_ai_cd.h"   // the [BossAI] knobs: attack cooldown 9BACFC, group turns, attack timer 2757A8, AI timers

// ---- standalone: Enemy AI works with Training off ----
// Its [BossAI] settings are its own (Mods\EnemyAI\Nioh3EnemyAI.ini; Training's old [BossAI] values are carried over once), it installs
// them itself once the game code is decrypted, and its boss scope ([BossAI] AttackCooldownScope = boss) comes from the Combat tool's
// boss list (boss_list: the Bosses tool's native / summoned / registered bosses with names). AttackRecoveryPct is the Combat tool's
// decide-frame hook (one copy, hook_claim'ed there): this mod sends its base % and scope (decide_install).
static const Nioh3CoreApi* g_ea_core;
static const N3CombatApi* volatile g_ea_cb;
static volatile LONG g_ea_cb_miss, g_ea_rec_asked, g_ea_rec_pct = 100;
static char g_ea_self[MAX_PATH];  // this DLL's folder (no trailing backslash)
static const N3CombatApi* EaCombat(void) {
    if (g_ea_cb) return g_ea_cb;
    const N3CombatApi* t = NULL;
    const Nioh3CoreApi* c = g_ea_core;
    if (!NIOH3_CORE_HAS_V4(c)) {
        HMODULE cm = GetModuleHandleW(L"Core.dll");
        Nioh3Core_GetApi_t get = cm ? (Nioh3Core_GetApi_t)GetProcAddress(cm, "Nioh3Core_GetApi") : NULL;
        c = get ? get(NIOH3_CORE_API_VERSION) : NULL;
        if (NIOH3_CORE_HAS_V4(c)) g_ea_core = c; else c = NULL;
    }
    if (c && c->svc_get) { uint32_t sz = 0; t = (const N3CombatApi*)c->svc_get(N3_COMBAT_SVC, N3_COMBAT_VERSION, &sz); if (t && sz < sizeof(N3CombatApi)) t = NULL; }
    if (!t) {
        HMODULE m = N3ModA("Nioh3Combat");
        const N3CombatApi* (*get)(void) = m ? (const N3CombatApi* (*)(void))GetProcAddress(m, "Nioh3Combat_GetApi") : NULL;
        t = get ? get() : NULL;
    }
    if (!t || t->hdr.size < sizeof(N3CombatApi) || t->hdr.version < N3_COMBAT_VERSION || !t->decide_install || !t->boss_list) {
        if (!InterlockedExchange(&g_ea_cb_miss, 1)) Log("Nioh3EnemyAI: Combat tool not loaded (Mods\\Tools\\Combat): AttackRecoveryPct stays stock, boss scope has no boss list");
        return NULL;
    }
    g_ea_cb = t;
    if (c && c->svc_acquire) c->svc_acquire(N3_COMBAT_SVC, "EnemyAI");
    return t;
}
static int EaInstall(int pct) {
    InterlockedExchange(&g_ea_rec_pct, pct);
    InterlockedExchange(&g_ea_rec_asked, 1);
    const N3CombatApi* t = EaCombat();
    return t ? t->decide_install(pct, g_acd_scope == ACD_SCOPE_ALL, "EnemyAI") : 0;
}
// AttackCooldownScope also scopes the decide frame: a later scope change goes to the tool with the same base %
static int EaInstallCooldownImpl(int pct, int scope) {
    const int r = AcdInstall(pct, scope);
    if (g_ea_rec_asked && g_ea_cb) g_ea_cb->decide_install((int)g_ea_rec_pct, scope == ACD_SCOPE_ALL, "EnemyAI");
    return r;
}
static long EaRecStateImpl(void) { const N3CombatApi* t = g_ea_cb; return t && t->decide_state ? t->decide_state() : 0; }
// the boss list for the boss scope: the Combat tool's (game thread, every 250 ms while a boss-scoped hook is in)
static int EaBossToAcd(const N3CbBoss* in, AcdBoss* out) {
    uint64_t c = 0, ai = 0;
    if (!in->actor || !Rd64(in->actor + 0x3B0, &c) || !c || !Rd64(c + 0x50, &ai) || !ai) return 0;  // brain = [[actor+0x3B0]+0x50]
    memset(out, 0, sizeof *out); out->ai = ai; out->actor = in->actor; out->chr = in->chr;
    memcpy(out->name, in->name, sizeof out->name < sizeof in->name ? sizeof out->name : sizeof in->name); out->name[sizeof out->name - 1] = 0;
    return 1;
}
static void EaListTick(void) {
    static DWORD s_t; static int s_last = -1;
    const DWORD now = GetTickCount();
    if (now - s_t < 250) return;
    s_t = now;
    if (g_acd_state != 1 && g_atk_state != 1 && g_tmr_state != 1 && g_gt_all_state != 1) return;
    const N3CombatApi* t = EaCombat();
    N3CbBoss cb[ACD_BOSS_MAX]; AcdBoss l[ACD_BOSS_MAX]; int n = 0;
    const int k = t ? t->boss_list(cb, ACD_BOSS_MAX) : 0;
    for (int i = 0; i < k && n < ACD_BOSS_MAX; ++i) n += EaBossToAcd(&cb[i], &l[n]);
    AcdPublish(l, n);
    if (n != s_last) {
        s_last = n;
        static int nLog; if (++nLog <= 60) {
            char m[400]; int o = snprintf(m, sizeof m, "AGGRO: bosses now %d", n);
            for (int i = 0; i < n && o < (int)sizeof m - 1; ++i) o += snprintf(m + o, sizeof m - (size_t)o, "%s %s (chr %u, ai %p)", i ? "," : ":", l[i].name, l[i].chr, (void*)l[i].ai);
            Log("%s", m);
        }
    }
}
static void EaCoreTick(void* ctx) {
    (void)ctx;
    __try { EaListTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { static int once; if (!once++) Log("Nioh3EnemyAI tick exception %08lX", GetExceptionCode()); }
}
// [BossAI] in its own ini. Once: Training's old values ([BossAI] in Mods\Training\Nioh3Training.ini, else the root copy) when this ini
// lacks the key; [BossAI] Migrated=1 marks it done.
static const char* const kEaKeys[] = {"AttackCooldownPct", "AttackCooldownScope", "AttackRecoveryPct", "GroupTurnLog", "GroupTurnsTogether"};
static void EaIniPath(char out[MAX_PATH]) { snprintf(out, MAX_PATH, "%s\\Nioh3EnemyAI.ini", g_ea_self); }
static void EaMigrate(const char* ini) {
    if (GetPrivateProfileIntA("BossAI", "Migrated", 0, ini) == 1) return;
    char root[MAX_PATH], old[MAX_PATH]; DWORD n = GetModuleFileNameA(0, root, sizeof root);
    if (!n || n >= sizeof root) return;
    { char* s = strrchr(root, '\\'); if (s) *s = 0; }
    snprintf(old, sizeof old, "%s\\Mods\\Training\\Nioh3Training.ini", root);
    if (GetFileAttributesA(old) == INVALID_FILE_ATTRIBUTES) snprintf(old, sizeof old, "%s\\Nioh3Training.ini", root);
    int copied = 0;
    if (GetFileAttributesA(old) != INVALID_FILE_ATTRIBUTES)
        for (size_t i = 0; i < sizeof kEaKeys / sizeof kEaKeys[0]; ++i) {
            char nv[32] = "", ov[32] = "";
            GetPrivateProfileStringA("BossAI", kEaKeys[i], "", nv, sizeof nv, ini);
            GetPrivateProfileStringA("BossAI", kEaKeys[i], "", ov, sizeof ov, old);
            if (nv[0] || !ov[0]) continue;
            WritePrivateProfileStringA("BossAI", kEaKeys[i], ov, ini);
            ++copied;
            Log("Nioh3EnemyAI: migrate [BossAI] %s = %s from %s", kEaKeys[i], ov, old);
        }
    WritePrivateProfileStringA("BossAI", "Migrated", "1", ini);
    Log("Nioh3EnemyAI: one-time move of the [BossAI] settings from Training's ini done (%d carried over); [BossAI] Migrated=1", copied);
}
static void EaApplyOwnIni(void) {
    char ini[MAX_PATH]; EaIniPath(ini);
    EaMigrate(ini);
    char sc[16] = {0}; GetPrivateProfileStringA("BossAI", "AttackCooldownScope", "boss", sc, sizeof sc, ini);
    const int cd = GetPrivateProfileIntA("BossAI", "AttackCooldownPct", 100, ini), scope = AcdScopeParse(sc);
    const int rec = GetPrivateProfileIntA("BossAI", "AttackRecoveryPct", 100, ini);
    const int gtLog = GetPrivateProfileIntA("BossAI", "GroupTurnLog", 0, ini), gtAll = GetPrivateProfileIntA("BossAI", "GroupTurnsTogether", 0, ini);
    Log("Nioh3EnemyAI: [BossAI] AttackCooldownPct %d, AttackCooldownScope %s, AttackRecoveryPct %d, GroupTurnLog %d, GroupTurnsTogether %d (%s)",
        cd, scope == ACD_SCOPE_ALL ? "all" : "boss", rec, gtLog, gtAll, ini);
    AcdInstall(cd, scope);    // human #152657: act-set cooldowns (9BACFC), 100 = stock (not installed)
    GtSetLog(gtLog);          // TASK #157091: read-only 2v1/3v1 attack turn log on the same hook
    GtSetAll(gtAll); GtAllInstall();  // TASK #158690: role by distance + other-attacking veto off
    AtkInstall(cd);           // TASK #152797: the AI attack timer (2757A8, C+0xF9C)
    TmrInstall(cd);           // TASK #153194: the AI timers algo+0x1098[12], bosses only
    if (rec != 100 || g_ea_rec_asked) EaInstall(rec);  // the Combat tool's decide frame (AttackRecoveryPct)
}
static DWORD WINAPI EaReadyThread(LPVOID p) {
    (void)p;
    static const uint32_t kSent[] = {0x9BACFC, 0x2757A8};
    const DWORD t0 = GetTickCount(); int ready = 0;
    while (!(ready = GrCodeReady(kSent, 2)) && GetTickCount() - t0 < 120000) Sleep(250);
    Log("Nioh3EnemyAI: %s after %lu ms", ready ? "game code decrypted" : "decrypt wait gave up (cooldown / attack timer patterns not found)", (unsigned long)(GetTickCount() - t0));
    GrVerify();
    EaApplyOwnIni();
    const int t = NIOH3_CORE_HAS_V4(g_ea_core) && g_ea_core->tick_add ? g_ea_core->tick_add(120, EaCoreTick, 0, 0, "EnemyAI") : 0;
    Log("Nioh3EnemyAI: own tick %s (boss list for the boss scope from the Combat tool)", t ? "on" : "REFUSED / no v4 Core: boss scope = no bosses");
    return 0;
}

__declspec(dllexport) int Nioh3Mod_Init(const void* api) {
    if (api && NIOH3_CORE_HAS_V4((const Nioh3CoreApi*)api)) g_ea_core = (const Nioh3CoreApi*)api;
    { HANDLE t = CreateThread(0, 0, EaReadyThread, 0, 0, 0); if (t) CloseHandle(t); }  // works with Training off: own settings, own tick
    return 7;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID x) {
    (void)x;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        InitializeCriticalSection(&g_logcs);
        B = (uintptr_t)GetModuleHandle(NULL);
        GetModuleFileNameA(0, g_dir, sizeof g_dir);
        { char* s = strrchr(g_dir, '\\'); if (s) *s = 0; }
        GetModuleFileNameA(h, g_ea_self, sizeof g_ea_self);
        { char* s = strrchr(g_ea_self, '\\'); if (s) *s = 0; }
        LogStart();
        GrInit(B, Log);
        g_gr_mod = "EnemyAI";
        Log("Nioh3EnemyAI loaded, base %p", (void*)B);
    } else if (reason == DLL_PROCESS_DETACH) {
        LogFlushAtDetach();
    }
    return TRUE;
}
