#include "../shared/n3modules.h"  // N3ModA/W: module .dll first, then the layout-1 root .asi (TASK #197037)
#include "../shared/meter_onoff_calc.h"  // human 2026-12-19: frame meter loaded = on ([Mods] FrameMeter is the switch), PstLoadIni / PstIniPoll
// user #22389: Practice stats, game side. Included by training.c after boss_vitals_game.h; PstTick runs on the game thread (h_pump, after BvTick).
// Decisions: practice_stats.h. Menu: Boss Rematch practice_stats_menu.h (Practice > Player page and the Boss pages).
// Training's log lines name a soul core by its item id
static const char* ScnLogName(unsigned itemId) { (void)itemId; return "?"; }
// Levers (notes/practice-stats-22389.md has the evidence table):
//   Player infinite Ki : player status st = [player+0x3A0]. The game's own Player::RecoverStamina binding (23AACA4, slot 397EA60) does
//                        GetPlayer 20A914(0) -> 5FB5C8([p+0x3A0]+0x98): cur +0x14 = max +0x18, i.e. st+0xAC = st+0xB0 (PROVEN, disasm). Same raw write
//                        here (like the ninjutsu gauges, FullNinjutsuGauge), guarded by sanity bounds; the first read is logged once.
//   Damage multipliers : TrHpScale (training_nofinisher.h), a user of the Combat tool's HP damage hook 329890 (HpDmgHookInstall); by attacker side.
//   Ki damage I deal / One-hit Ki break (user #22588): TrKiScale / TrKiAdjust / TrKiObserve, users of the Combat tool's Ki damage hook 329E9D.
//   Boss Ki drain      : Training bosses (BvActor) lose BossKiDrainPerSec Ki per second via KiSetCur at 20 Hz, floor 0.5, never during a Ki break /
//                        HP-0 window / infinite Ki.
//   Hold Ki break      : user #22918, PstHoldBreak (break timers K+0x74 / K+0x7C / ctrl+0x1014 kept running, AI held off while a Training boss is broken).
//   Ki break log / Hold Ki break v2 / Ki floor depth: user #23013 (notes/human-boss-negative-ki-23013.md designs 1-3), see 'user #23013' below.
//   Time of day / Weather: user #22942, now only in Nioh3Weather.dll (mod/weather/weather.c, #204526); Get/Set here relay to it.
// Gameplay stats remain Practice-only (g_pst_live). Time of day / weather are global Display settings (#38871); Nioh3Weather
// moves the old [Practice] TimeOfDayMin / Weather keys into Nioh3Weather.ini on its first boot.
static volatile LONG g_pst_logs; static DWORD g_pst_t; static int g_pst_kiFail, g_pst_kiSeen; static int g_pst_drainOn[N3T_SLOTS];
static void PstLog(const char* fmt, ...) { if (InterlockedIncrement(&g_pst_logs) > 200) return; char m[400]; va_list ap; va_start(ap, fmt); vsnprintf(m, sizeof m, fmt, ap); va_end(ap); Log("%s", m); }
#include "practice_stats_ini.h"  // [Practice] key names, PstLoadIni / PstSaveThread / PstIniPoll (Training)
static __attribute__((noinline)) void PstPlayerKi(void) {
    uint64_t me = PlayerChar(), st = 0;
    if (!me || !Rd64(me + 0x3A0, &st) || !st) return;
    float kc = 0, km = 0;
    __try {
        volatile float* cur = (volatile float*)(st + 0xAC); kc = *cur; km = *(volatile float*)(st + 0xB0);
        if (!g_pst_kiSeen) { g_pst_kiSeen = 1; PstLog("PRACTICE infinite Ki: player Ki read %.1f / %.1f (st %p +0xAC / +0xB0)", kc, km, (void*)st); }
        if (PstPlayerKiRefill(1, kc, km)) {
            *cur = km;  // = Player::RecoverStamina 5FB5C8(st+0x98): +0x14 = +0x18
            if (g_pst_kiSeen == 1) { g_pst_kiSeen = 2; PstLog("PRACTICE infinite Ki applied: player Ki %.1f -> %.1f (logged once)", kc, km); }
        } else if ((!(km > 0.0f) || km > 100000.0f) && !g_pst_kiFail) { g_pst_kiFail = 1; PstLog("PRACTICE infinite Ki: player Ki max %.1f looks wrong, not written (logged once)", km); }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return; }
}
// actor status block (actor +0x3A0): +0x48 == 1 dead, or +0x50 (max HP) 0 = gone. Raw reads: call it inside the caller's __try.
static inline int PstStatusDead(uint64_t st) { return *(volatile int32_t*)(st + 0x48) == 1 || !*(volatile uint64_t*)(st + 0x50); }
static __attribute__((noinline)) void PstBossDrain(int s, int dt) {
    const uint64_t a = BvActor(s);
    uint64_t st = 0, ai = 0; float kc = 0, km = 0, t = 0; int dead = 0, broken = 0;
    if (!a || !Rd64(a + 0x3A0, &st) || !st || !Rd64(a + 0x3B0, &ai) || !ai) { g_pst_drainOn[s] = 0; return; }
    __try {
        dead = PstStatusDead(st);
        kc = *(volatile float*)(st + 0xAC); km = *(volatile float*)(st + 0xB0);
        broken = KbState(ai, 0x23) || ((uint8_t (*)(uint64_t))GrFn(0x844FE4))(st + 0x98) || kc <= 0.0f;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return; }
    const int nf = BvNfSlot(a), window = nf >= 0 && g_nf[nf].win == 1;
    if (!PstKiDrain(g_pst.v[PS_BOSS_KI_DRAIN], dt, dead, window, broken, g_bv[s].infKi, kc, km, &t)) return;
    __try { ((void (*)(uint64_t, float))GrFn(0x2F88D0))(st + 0x98, t); } __except (EXCEPTION_EXECUTE_HANDLER) { return; }
    if (!g_pst_drainOn[s]) { g_pst_drainOn[s] = 1; PstLog("PRACTICE Ki drain Boss %c %p: %d Ki per second (Ki %.1f / %.1f -> %.1f)", 'A' + s, (void*)a, g_pst.v[PS_BOSS_KI_DRAIN], kc, km, t); }
}
// Boss speed (notes/boss-speed-lever-22389.md): ComputeMotionSpeed 134E68 is the Combat tool's hook (tools/combat/combat_speed.h); Training
// answers its speed users: a Training/Rematch boss (BvActor) gets BossSpeedPct, the player PlayerSpeedPct, everyone else 100. A Boss Rush
// boss while a rush is live takes the rush speed instead (the tool decides). Takes effect at the next motion start / layer refresh.
static volatile LONG g_pst_spd_hooked;
// #43283: a Boss Match is a Training session that is not Practice. g_bmd_on is the wrong flag: a loot or no-finisher menu change clears it. This never writes g_pst.v.
static int PstBossMatchOn(void) { return g_tr.active ? !g_tr.practice : NativeSlotsActive(); }
static __attribute__((noinline)) int PstIsBossActor(uint64_t a) {
    if (!a) return 0;
    for (int s = 0; s < N3T_SLOTS; ++s) if (BvActor(s) == a) return 1;
    return 0;
}
static int PstPlayerAllowed(void) { return TrModOn() && (g_pst_live || !g_cd_online); }
static int TrSpeedPct(void* ctx, uint64_t a, int isPlayer) {
    (void)ctx;
    const int bp = g_pst_live ? PstBossMatchEffective(PS_BOSS_SPEED, g_pst.v[PS_BOSS_SPEED], PstBossMatchOn()) : 100;
    const int pp = PstPlayerAllowed() ? g_pst.v[PS_PLAYER_SPEED] : 100;
    if (bp == 100 && pp == 100) return 100;
    return PstClamp(PS_PLAYER_SPEED, isPlayer ? pp : PstIsBossActor(a) ? bp : 100);
}
static void PstSpdHookInstall(void) {
    if (g_pst_spd_hooked == 1 || g_pst_spd_hooked == 2) return;
    const uint32_t caps = TcbWant(N3CB_CAP_SPEED, g_pst.v[PS_BOSS_SPEED] != 100 ? "BossSpeedPct" : "PlayerSpeedPct");
    if (!Tcb()) { g_pst_spd_hooked = 2; Log("hook ComputeMotionSpeed 134E68: the Combat tool is not loaded, boss / player speed off"); return; }
    if (!(caps & N3CB_CAP_ATTACKER)) return;  // the tool waits for the game code: asked again next time
    g_pst_spd_hooked = (caps & N3CB_CAP_SPEED) ? 1 : 2;
    Log("hook ComputeMotionSpeed 134E68: %s (Combat tool; boss speed #22389)", g_pst_spd_hooked == 1 ? "on" : "not on this game version, boss / player speed off");
}
// user #23013 (Kagetoki / Jubei 'negative Ki'), notes/human-boss-negative-ki-23013.md. Static RE re-checked on re/Nioh3.dump.exe (decomp.cmd, 2026-10-22):
//   KiFloor 2F89C8() : sub rsp,28h | mov rcx,[45B9E30] | mov edx,7E3Dh | mov rcx,[rcx+230h] | call 608530 -> rec ? (float)int[rec+10h] * float[rec+18h] : 0.0.
//                      No argument: one floor for every actor. Callers: KiSetCur 2F88D0 (call at 2F8914) and KiDamage 844604 (call at 84464E), nothing else.
//   KiSetCur 2F88D0(K, v): cur K+0x14 = min(max(v, KiFloor()), max(0, K+0x18 - K+0x88)); while KiIsExhausted 844FE4 a RISE of cur adds to K+0x60
//                      (capped at max) and subtracts from K+0x58 / K+0x5C (floor 0).
//   KiDamage 844604(K, amt): unless KiDamageImmune 2F8884: KiSetCur(K, cur - amt); then if exhausted and amt > 0: K+0x60 = max(K+0x60 - amt, KiFloor()).
//   KiTick 2F8068: Ki regen only while K+0x54 != 0; while K+0x74 > 0 it counts down and K+0x58 = clamp(K+0x58 + dt * K+0x6C, 0, K+0x5C) (2F8800);
//                      when K+0x74 runs out: K+0x58 = K+0x5C, and if K+0x7C <= 0 KiBreakClear 8455B4 (= recovered); else K+0x7C counts down unless
//                      K+0x85 != 0, KiBreakClear at <= 0. KiBreakClear zeroes K+0x58..+0x67 (so K+0x60 too), +0x68/+0x6C, +0x80..+0x85, timers +0x70..+0x7C = -1.
//   Both KiFloor call sites keep K in rbx and, MSVC LTCG style, expect xmm1..xmm5 to survive the call (2F8919 subss xmm1,xmm0 / 84464E..663 uses xmm3),
//   so the floor hook is a call-site stub that saves rcx rdx r8..r11 + xmm1..xmm5 (the PsHook D90C0 stub pattern), passes rbx as K and calls KfFloor.
static struct { uint64_t a; int aiOff, nAi; DWORD tAi, t0; LONG nTop, nKi; float kiLow; int v2; uint8_t sav54, sav85; LONG nV2; } g_pst_hb[N3T_SLOTS];  // Hold Ki break (v2 = Ki-pool method, #23013)
static volatile uint64_t g_kf_K[N3T_SLOTS];  // Ki struct K (= st + 0x98) of each Training boss, refreshed by PstTick at 20 Hz (compared, never dereferenced)
static volatile LONG g_kf_hooked, g_kf_logs, g_kl_lines; static int g_kf_fnOk = -1;
static __attribute__((noinline)) int KfFnOk(void) {  // KiFloor 2F89C8 is the function above (also guards the direct calls below)
    if (g_kf_fnOk < 0) { __try { g_kf_fnOk = !memcmp((void*)(B + Grva(0x2F89C8)), "\x48\x83\xEC\x28\x48\x8B\x0D", 7) && !memcmp((void*)(B + Grva(0x2F89D3)), "\xBA\x3D\x7E\x00\x00\x48\x8B\x89\x30\x02\x00\x00\xE8", 13); } __except (EXCEPTION_EXECUTE_HANDLER) { g_kf_fnOk = 0; } }
    return g_kf_fnOk;
}
static __attribute__((noinline)) float KfStock(void) { float f = 0.0f; if (!KfFnOk()) return 0.0f; __try { f = ((float (*)(void))GrFn(0x2F89C8))(); } __except (EXCEPTION_EXECUTE_HANDLER) { f = 0.0f; } return f; }
static int KfBossSlot(uint64_t K) { if (!K) return -1; for (int s = 0; s < N3T_SLOTS; ++s) if (g_kf_K[s] == K) return s; return -1; }
static void KfRefresh(int live) {
    for (int s = 0; s < N3T_SLOTS; ++s) { uint64_t a = live ? BvActor(s) : 0, st = 0; g_kf_K[s] = a && Rd64(a + 0x3A0, &st) && st ? st + 0x98 : 0; }
}
// effective floor of K for a given stock value: KiFloorDepth for a Training boss while the hook is on, else stock
static __attribute__((noinline)) float KfEffective(uint64_t K, float stock) {
    const int pct = PstBossMatchEffective(PS_KI_FLOOR, g_pst.v[PS_KI_FLOOR], PstBossMatchOn());
    if (g_kf_hooked != 1 || pct == 100 || !g_pst_live || KfBossSlot(K) < 0) return stock;
    float mx = 0.0f; __try { mx = *(volatile float*)(K + 0x18); } __except (EXCEPTION_EXECUTE_HANDLER) { return stock; }
    return PstKiFloor(stock, mx, pct, 1);
}
static float KfFloor(uint64_t K) {  // called by the stub instead of KiFloor 2F89C8, K = the caller's rbx
    const float stock = ((float (*)(void))GrFn(0x2F89C8))();
    if (PstBossMatchEffective(PS_KI_FLOOR, g_pst.v[PS_KI_FLOOR], PstBossMatchOn()) == 100 || !g_pst_live) return stock;
    const float r = KfEffective(K, stock);
    if (r != stock && InterlockedIncrement(&g_kf_logs) <= 10) Log("PRACTICE Ki floor depth %d %%: Training boss K %p floor %.1f -> %.1f", g_pst.v[PS_KI_FLOOR], (void*)K, stock, r);
    return r;
}
static uint8_t* KfStub(uint8_t* site) {
    static const uint8_t c0[] = {
        0x51, 0x52, 0x41, 0x50, 0x41, 0x51, 0x41, 0x52, 0x41, 0x53,           // push rcx rdx r8 r9 r10 r11 (entry rsp = 8 mod 16 -> still 8)
        0x48, 0x83, 0xEC, 0x78,                                               // sub rsp,78h (20h shadow + 5 xmm) -> rsp 16-aligned for the call
        0x0F, 0x11, 0x4C, 0x24, 0x20, 0x0F, 0x11, 0x54, 0x24, 0x30, 0x0F, 0x11, 0x5C, 0x24, 0x40,
        0x0F, 0x11, 0x64, 0x24, 0x50, 0x0F, 0x11, 0x6C, 0x24, 0x60,           // movups [rsp+20h..60h], xmm1..xmm5
        0x48, 0x8B, 0xCB,                                                     // mov rcx,rbx (K)
        0x48, 0xB8 };                                                         // mov rax, imm64 (KfFloor)
    static const uint8_t c1[] = {
        0xFF, 0xD0,                                                           // call rax (result in xmm0)
        0x0F, 0x10, 0x4C, 0x24, 0x20, 0x0F, 0x10, 0x54, 0x24, 0x30, 0x0F, 0x10, 0x5C, 0x24, 0x40,
        0x0F, 0x10, 0x64, 0x24, 0x50, 0x0F, 0x10, 0x6C, 0x24, 0x60,           // movups xmm1..xmm5
        0x48, 0x83, 0xC4, 0x78,                                               // add rsp,78h
        0x41, 0x5B, 0x41, 0x5A, 0x41, 0x59, 0x41, 0x58, 0x5A, 0x59,           // pop r11 r10 r9 r8 rdx rcx
        0xC3 };                                                               // ret
    uint8_t* s = NearPage(site); if (!s) return 0;
    int k = 0; memcpy(s, c0, sizeof c0); k += sizeof c0; *(uint64_t*)(s + k) = (uint64_t)KfFloor; k += 8; memcpy(s + k, c1, sizeof c1); k += sizeof c1;
    FlushInstructionCache(GetCurrentProcess(), s, k);
    return s;
}
static void KfHookInstall(void) {
    if (g_kf_hooked) return;
    g_kf_hooked = 2;
    uint8_t* s1 = (uint8_t*)(B + Grva(0x2F8914)); uint8_t* s2 = (uint8_t*)(B + Grva(0x84464E));
    int ok = 0;
    __try {
        const uint8_t* kd = (const uint8_t*)(B + Grva(0x844604));
        // v2.02: 84464E sits right after `jbe` (76 ED); DLC2 PGO cold-split: KiDamage+0x48 has `jbe; jmp rel32 -> s2` (0x3F1F14 -> 0x1B75958).
        const int s2_pre_ok = !memcmp(s2 - 2, "\x76\xED", 2) ||
            (Grva(0x844604) && !memcmp(kd + 0x48, "\x76\xED\xE9", 3) && (uintptr_t)(kd + 0x4F) + *(const int32_t*)(kd + 0x4B) == (uintptr_t)s2);
        ok = KfFnOk()
            && !memcmp((void*)(B + Grva(0x2F88F6)), "\x48\x8B\xD9", 3) && !memcmp(s1 - 3, "\x0F\x28\xD4", 3) && !memcmp(s1 + 5, "\xF3\x0F\x5C\xC8", 4)       // KiSetCur: mov rbx,rcx .. call KiFloor; subss xmm1,xmm0
            && !memcmp((void*)(B + Grva(0x84460F)), "\x48\x8B\xD9", 3) && s2_pre_ok && !memcmp(s2 + 5, "\xF3\x0F\x10\x53\x60", 5)                             // KiDamage: mov rbx,rcx .. call KiFloor; movss xmm2,[rbx+60h]
            && s1[0] == 0xE8 && (uintptr_t)(s1 + 5) + *(int32_t*)(s1 + 1) == B + Grva(0x2F89C8) && s2[0] == 0xE8 && (uintptr_t)(s2 + 5) + *(int32_t*)(s2 + 1) == B + Grva(0x2F89C8);
    } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
    if (!ok) { Log("hook Ki floor 2F8914 / 84464E: bytes differ, Ki floor depth off"); PSkip_Off("Training", "hook Ki floor 2F8914 / 84464E", "KiFloorDepth");  /* #163749 */ return; }
    uint8_t* t1 = KfStub(s1); uint8_t* t2 = KfStub(s2);
    if (!t1 || !t2) { Log("hook Ki floor: no stub page, Ki floor depth off"); return; }
    if (!NfPatchCall(s1, B + Grva(0x2F89C8), t1, "Ki floor 2F8914")) return;
    if (!NfPatchCall(s2, B + Grva(0x2F89C8), t2, "Ki floor 84464E")) { NfPatchCall(s1, (uintptr_t)t1, (uint8_t*)(B + Grva(0x2F89C8)), "Ki floor 2F8914 undo"); return; }
    g_kf_hooked = 1;
    Log("hook Ki floor 2F8914 (KiSetCur) + 84464E (KiDamage): on (user #23013: KiFloorDepth %d %%, stock floor %.1f)", g_pst.v[PS_KI_FLOOR], KfStock());
}
// user #23013 design 1 'KiLog': log only. Every 100 ms while a Training boss is Ki-broken (state 0x23 || KiIsExhausted || Ki <= 0): the Ki pool fields
// and the floor; one start / end line per break. Per hit: PstKiDamage (KiDamage call 329E9D) logs amount and cur / K+0x60 before and after.
static struct { uint64_t a; int on; DWORD t0, tLast; LONG n; } g_kl[N3T_SLOTS];
static __attribute__((noinline)) int KlRead(uint64_t K, float* f, uint8_t* b) {  // f: cur max 58 5C 60 74 7C ; b: 83 54 85
    __try {
        f[0] = *(volatile float*)(K + 0x14); f[1] = *(volatile float*)(K + 0x18); f[2] = *(volatile float*)(K + 0x58); f[3] = *(volatile float*)(K + 0x5C);
        f[4] = *(volatile float*)(K + 0x60); f[5] = *(volatile float*)(K + 0x74); f[6] = *(volatile float*)(K + 0x7C);
        b[0] = *(volatile uint8_t*)(K + 0x83); b[1] = *(volatile uint8_t*)(K + 0x54); b[2] = *(volatile uint8_t*)(K + 0x85);
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    return 1;
}
static void KlLog(const char* fmt, ...) { if (InterlockedIncrement(&g_kl_lines) > 6000) return; char m[600]; va_list ap; va_start(ap, fmt); vsnprintf(m, sizeof m, fmt, ap); va_end(ap); Log("%s", m); }
static __attribute__((noinline)) void KlTick(int s) {
    const uint64_t a = BvActor(s);
    if (g_kl[s].a != a) memset(&g_kl[s], 0, sizeof g_kl[s]);
    if (!a) return;
    uint64_t st = 0, ai = 0; float f[7]; uint8_t b[3]; int s23 = 0, exh = 0, dead = 0;
    if (!Rd64(a + 0x3A0, &st) || !st || !Rd64(a + 0x3B0, &ai) || !ai) return;
    const uint64_t K = st + 0x98;
    __try { dead = PstStatusDead(st); if (!dead) { s23 = KbState(ai, 0x23); exh = ((uint8_t (*)(uint64_t))GrFn(0x844FE4))(K) != 0; } } __except (EXCEPTION_EXECUTE_HANDLER) { return; }
    if (!KlRead(K, f, b)) return;
    g_kl[s].a = a;
    const int broken = !dead && (s23 || exh || (f[1] > 0.0f && f[1] <= 100000.0f && f[0] <= 0.0f));
    const DWORD now = GetTickCount();
    if (!broken) {
        if (g_kl[s].on) KlLog("KILOG end #%ld Boss %c %p after %lu ms: Ki %.1f / %.1f K+58 %.2f +5C %.2f +60 %.2f +74 %.3f +7C %.3f +83 %u%s", g_kl[s].n, 'A' + s, (void*)a, now - g_kl[s].t0, f[0], f[1], f[2], f[3], f[4], f[5], f[6], b[0], dead ? " (dead)" : "");
        g_kl[s].on = 0; return;
    }
    const float stock = KfStock(), eff = KfEffective(K, stock);
    if (!g_kl[s].on) { g_kl[s].on = 1; g_kl[s].t0 = now; g_kl[s].tLast = 0; g_kl[s].n++;
        KlLog("KILOG start #%ld Boss %c %p chr %u: Ki %.1f / %.1f floor %.1f (stock %.1f, depth %d %%) state23 %d exhausted %d", g_kl[s].n, 'A' + s, (void*)a, Nioh3Training_SlotChr(s), f[0], f[1], eff, stock, g_pst.v[PS_KI_FLOOR], s23, exh); }
    if (g_kl[s].tLast && now - g_kl[s].tLast < 100) return;
    g_kl[s].tLast = now;
    KlLog("KILOG Boss %c +%lu ms: cur %.1f max %.1f K+58 %.2f +5C %.2f +60 %.2f +74 %.3f +7C %.3f +83 %u | floor %.1f (stock %.1f) | 23 %d exh %d regen54 %u pause85 %u%s",
        'A' + s, now - g_kl[s].t0, f[0], f[1], f[2], f[3], f[4], f[5], f[6], b[0], eff, stock, s23, exh, b[1], b[2], g_pst_hb[s].a == a ? (g_pst_hb[s].v2 ? " held v2" : " held v1") : "");
}
static __attribute__((noinline)) void KlHit(uint64_t K, float amt0, float amt, float c0, float s0, uint8_t r) {
    float f[7]; uint8_t b[3]; const int s = KfBossSlot(K);
    if (s < 0 || !KlRead(K, f, b)) return;
    if (amt != amt0) KlLog("KILOG hit Boss %c: Ki damage %.1f (scaled to %.1f), cur %.1f -> %.1f, K+60 %.2f -> %.2f, K+74 %.3f +7C %.3f +83 %u, ret %u", 'A' + s, amt0, amt, c0, f[0], s0, f[4], f[5], f[6], b[0], r);
    else KlLog("KILOG hit Boss %c: Ki damage %.1f, cur %.1f -> %.1f, K+60 %.2f -> %.2f, K+74 %.3f +7C %.3f +83 %u, ret %u", 'A' + s, amt0, c0, f[0], s0, f[4], f[5], f[6], b[0], r);
}
// user #22588 'Ki damage I deal' (PS_KI_DEALT) and 'One-hit Ki break' (PS_ONE_HIT_KI). Static RE (re/Nioh3.dump.exe, capstone): KiDamage 844604(rcx = K,
// xmm1 = amount) = if !KiDamageImmune 2F8884(K): KiSetCur 2F88D0(K, [K+0x14] - amount). Its only call in the hit apply 327DEC is 329E9D:
//   329E1B..329E31  bl = 2A3758([victim+0x3A0]+0x98) = 'Ki <= 0' BEFORE the hit   (victim = 327DD4(hit), hit = r13)
//   329E89          mov r14d,98h | movaps xmm1,xmm13 | mov rcx,[rax+3A0h] | add rcx,r14 | call 844604
//   329F25..329F46  if !bl && 2A3758(K) (Ki <= 0 AFTER) -> the native Ki-break transition (78C530 ...)
// The hook at 329E9D and the attacker getter 325F40 are the Combat tool's (tools/combat/combat_hits.h); Training's users below. One-hit: the amount becomes cur + max(scaled, 1),
// so the same hit crosses 0 = the native break (the NOFIN prime 0.5 relies on the same crossing, live #9319). Infinite boss Ki wins (no forced break).
static volatile LONG g_pst_ki_hooked, g_pst_ki_logs;  // 0 not asked / the tool not ready, 1 on, 2 not available
static __attribute__((noinline)) float PstKiScale(uint64_t K, float amt, uint64_t hit, uint64_t atk) {
    const int pOk = PstPlayerAllowed();
    const int kd = pOk ? g_pst.v[PS_KI_DEALT] : 100;
    const int dealt = pOk ? g_pst.v[PS_DMG_DEALT] : 100;
    const int one = g_pst_live ? PstBossMatchEffective(PS_ONE_HIT_KI, g_pst.v[PS_ONE_HIT_KI], PstBossMatchOn()) : 0;
    const int boss = g_pst_live ? g_pst.v[PS_DMG_TAKEN] : 100;
    if ((kd == 100 && !one && dealt == 100 && boss == 100) || !K || !hit || !atk) return amt;
    uint64_t me = PlayerChar(), pst = 0; if (me) Rd64(me + 0x3A0, &pst);
    const int atkPlayer = me && atk == me, vicPlayer = pst && pst + 0x98 == K;
    // user #23924: a Training boss's hit on the player also scales the Ki damage (Damage boss deals); the boss's hit on anyone else is left alone
    if (!atkPlayer) {
        if (!vicPlayer || boss == 100 || !PstIsBossActor(atk)) return amt;
        const float r = PstScaleKi(amt, boss);
        if (r != amt && InterlockedIncrement(&g_pst_ki_logs) <= 30) PstLog("PRACTICE Ki damage: boss hit on the player, Ki damage %.1f -> %.1f (x%d.%02d)", amt, r, boss / 100, boss % 100);
        return r;
    }
    if (vicPlayer) return amt;
    const int pct = PstKiPct(1, 0, 0, kd, dealt, boss);
    int slot = -1, blocked = 1; uint64_t a = 0;
    for (int s = 0; s < N3T_SLOTS && slot < 0; ++s) { uint64_t st = 0; a = BvActor(s); if (a && Rd64(a + 0x3A0, &st) && st && st + 0x98 == K) slot = s; }
    const float cur = *(volatile float*)(K + 0x14);
    if (slot >= 0 && one) {
        uint64_t st = K - 0x98, ai = 0; const int nf = BvNfSlot(a);
        const int dead = PstStatusDead(st);
        blocked = dead || g_bv[slot].infKi || (nf >= 0 && g_nf[nf].win == 1) || ((uint8_t (*)(uint64_t))GrFn(0x844FE4))(K) || (Rd64(a + 0x3B0, &ai) && ai && KbState(ai, 0x23));
    }
    const float r = PstKiDmg(atkPlayer, vicPlayer, slot >= 0, pct, one, blocked, cur, amt);
    if (r != amt && InterlockedIncrement(&g_pst_ki_logs) <= 30)
        PstLog("PRACTICE Ki damage: player hit on %s, Ki %.1f, Ki damage %.1f -> %.1f (x%d.%02d%s)", slot >= 0 ? "a Training boss" : "a non-Training target", cur, amt, r, pct / 100, pct % 100, r > PstScaleKi(amt, pct) ? ", ONE-HIT Ki BREAK" : "");
    return r;
}
// Combat Ki users (was PstKiDamage around the call 329E9D): the Practice Ki % (SCALE), the delayed infinite boss Ki floor (ADJUST,
// then the KiLog snapshot right before the game's call) and the KiLog hit line (OBSERVE). The meters are Combat users themselves.
static float g_kl_c0, g_kl_s0; static int g_kl_on;  // KiLog snapshot of this hit (game thread)
static void TrKiScale(void* ctx, N3CbKiHit* h) { (void)ctx; h->amt = PstKiScale(h->K, h->amt, h->hit, h->attacker); }
static void TrKiPre(void* ctx, N3CbKiHit* h) { (void)ctx; if (g_dmgx > 1) h->flags |= N3CB_HIT_NO_SCORE; }
static void TrKiAdjust(void* ctx, N3CbKiHit* h) {
    (void)ctx;
    if (g_dmgx > 1) h->amt = DmgxScaleKi(h->amt, g_dmgx, (h->flags & N3CB_HIT_ATK_PLAYER) != 0, (h->flags & N3CB_HIT_VIC_PLAYER) != 0);
    h->amt = BvKiDmgFloor(h->K, h->amt);  // #127382: delayed infinite boss Ki, no break from small hits
    g_kl_on = g_pst.v[PS_KI_LOG] && g_pst_live && KfBossSlot(h->K) >= 0;  // user #23013 KiLog: one line per Ki-damage hit on a Training boss
    if (g_kl_on) { __try { g_kl_c0 = *(volatile float*)(h->K + 0x14); g_kl_s0 = *(volatile float*)(h->K + 0x60); } __except (EXCEPTION_EXECUTE_HANDLER) { } }
}
static void TrKiObserve(void* ctx, N3CbKiHit* h) {
    (void)ctx;
    if (g_kl_on) { g_kl_on = 0; __try { KlHit(h->K, h->raw, h->amt, g_kl_c0, g_kl_s0, (uint8_t)h->result); } __except (EXCEPTION_EXECUTE_HANDLER) { } }
}
static void PstKiHookInstall(void) {
    if (g_pst_ki_hooked) return;
    const uint32_t caps = TcbWant(N3CB_CAP_KI | N3CB_CAP_ATTACKER, "Ki damage I deal / one-hit Ki break / Ki users");
    if (!Tcb()) { g_pst_ki_hooked = 2; Log("hook Ki damage 329E9D: the Combat tool is not loaded, Ki damage I deal / one-hit Ki break off"); return; }
    if (!(caps & N3CB_CAP_ATTACKER)) return;  // the tool waits for the game code (or no attacker getter: see its log): asked again next time
    g_pst_atk_ok = 1;
    g_pst_ki_hooked = (caps & N3CB_CAP_KI) ? 1 : 2;
    if (g_pst_ki_hooked == 1) Log("hook Ki damage 329E9D: on through the Combat tool (user #22588: Ki damage I deal %d %%, one-hit Ki break %d)", g_pst.v[PS_KI_DEALT], g_pst.v[PS_ONE_HIT_KI]);
    else Log("hook Ki damage 329E9D: not on this game version (Combat tool), Ki damage I deal / one-hit Ki break off");
}
static __attribute__((noinline)) void PstPlayerNin(void) {
    uint64_t me = PlayerChar(), st = 0;
    if (!me || !Rd64(me + 0x3A0, &st) || !st) return;
    const int dlc2 = TrIsDlc2();
    const int nslots = dlc2 ? 6 : 3;
    const uint32_t base = dlc2 ? 0x37ECu : 0x36ACu;
    for (int k = 0; k < nslots; ++k) {
        __try {
            volatile float* cur = (volatile float*)(st + base + (uint32_t)k * 0x30u); const float c = *cur, m = *(volatile float*)(st + base + 4u + (uint32_t)k * 0x30u);
            if (PstNinjutsuFill(1, c, m)) { *cur = m; if (InterlockedIncrement(&g_pst_logs) <= 6) PstLog("PRACTICE infinite ninjutsu: gauge %d %.1f -> %.1f", k, c, m); }
        } __except (EXCEPTION_EXECUTE_HANDLER) { return; }
    }
}
#include "../common/soul_use_game.h"  // soul core use detection + infinite soul cores (the Style Meter reads the same counts)
// 'Reset fight' (user #22592): one press = every Training boss full HP + Ki (BV_REFILL) and back at its start point (Nioh3Training_ResetBossPos),
// player full HP + Ki, player back at the Practice start (g_tr.pp, the round-1 player pose that TrainRetry / TrainLost also Warp to).
// Boss parts reuse the existing exports (they queue to the game thread); the player parts run in PstResetFightTick on the game thread.
static volatile LONG g_pst_reset_req; static volatile LONG g_pst_reset_warp;
static __attribute__((noinline)) void PstResetFightTick(void) {
    if (!InterlockedExchange(&g_pst_reset_req, 0)) return;
    const int warp = InterlockedExchange(&g_pst_reset_warp, 0);
    int w = -9; const int all = TripsRefill();  // everything a Fight again gives
    if (warp && g_tr.active && g_tr.hasStart) {
        TrSafeStart("reset fight");
        __try { w = PlayerRecoveryWarp(g_tr.pp); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("RESETFIGHT player Warp faulted %08lX", GetExceptionCode()); }
    }
    Log("RESETFIGHT player: refill by the Trips tool %d, back to start %s (Warp %d, start %.0f %.0f %.0f)", all, warp ? "requested" : "no start recorded", w, g_tr.pp[0], g_tr.pp[1], g_tr.pp[2]);
}
// user #22918 'Hold Ki break' (PS_HOLD_KI_BREAK). Native break timers (static RE of re/Nioh3.dump.exe, capstone; not run in game):
//   KiTick 2F8068(K = st+0x98, dt): K+0x74 counts down by dt while > 0; at <= 0 the phase-2 timer K+0x7C counts down (unless K+0x85), then
//     KiBreakClear 8455B4 + K+0x81 = 1 (= recovered). KiIsExhausted 844FE4 = K+0x5C > 0 || K+0x74 > 0 || K+0x7C > 0 || K+0x83.
//   8D8CC0(ctrl): runtime bit 0x3A (ctrl+0x1060, = StateTest 0x23) with ctrl+0x1014 > 0: -= dt (ctrl+0x40); cleared at <= 0, or at once when
//     8D8D58 is false (481290, or none of ctrl+0xA8 bit 41 / StateTest 0xA / StateTest 9). A4F098 sets the bit and ctrl+0x1014 = the break length.
// Hold (20 Hz, PstTick on the game thread): while a Training boss is naturally Ki-broken, every RUNNING timer above is kept >= PST_HB_HOLD_S (never
// started from idle), and its AI is held off (668D74, re-applied every 100 ms when the game turns it back on, like the NOFIN HP-0 window AI hold).
// Release (toggle OFF, boss dead / gone, session over, or the game itself ended the break, e.g. a grapple): nothing more is written, so the native
// timers run out within PST_HB_HOLD_S = the normal recovery, and the AI comes back (66982C) if the hold switched it off.
// The HP-0 window of KiBreakNoFinisher owns its boss (its own AI hold): never held there.
// user #23013 HoldKiBreakV2 = 1 (method 2, notes/human-boss-negative-ki-23013.md design 2; HoldKiBreak still switches the hold on / off): instead of the
// timer top-ups above, each tick of a held boss: Ki cur = floor (KiSetCur 2F88D0, so the native clamp applies), K+0x60 = floor (the negative pool KiDamage
// pushes down while exhausted), K+0x58 = K+0x5C = 0, Ki regen off (K+0x54 = 0, KiTick 2F8068 only regenerates while it is set). The note's 'the climb
// never completes' does not hold the break by itself: KiTick ends it when the timers run out (phase 1 K+0x74, then K+0x7C), so v2 also sets the
// native phase-2 pause K+0x85 = 1 and keeps a RUNNING phase-1 timer >= PST_HB_HOLD_S (PstHbTop, as v1). AI held off as in v1.
// Release: K+0x54 / K+0x85 back to the values saved at the start, then KiBreakClear 8455B4(K) (skipped when the boss died), AI back.
#define PST_HB_HOLD_S 1.0f
static __attribute__((noinline)) int PstHbTop(volatile float* p) { float o = 0; __try { if (PstHoldTimer(*p, PST_HB_HOLD_S, &o)) { *p = o; return 1; } } __except (EXCEPTION_EXECUTE_HANDLER) { } return 0; }
static int g_pst_kbc_ok = -1;  // KiBreakClear 8455B4: xor eax,eax | mov [rcx+5Ch],rax | mov [rcx+64h],eax
static __attribute__((noinline)) void PstHbV2Restore(int s, int dead) {
    const uint64_t a = g_pst_hb[s].a; uint64_t st = 0;
    if (!a || !Rd64(a + 0x3A0, &st) || !st) return;
    const uint64_t K = st + 0x98; int clr = 0;
    if (g_pst_kbc_ok < 0) { g_pst_kbc_ok = !memcmp((void*)(B + Grva(0x8455B4)), "\x33\xC0\x48\x89\x41\x5C\x89\x41\x64", 9); if (!g_pst_kbc_ok) PSkip_Off("Training", "PRACTICE hold Ki break v2 KiBreakClear 8455B4", "HoldKiBreakV2"); }  /* #163749 */
    __try {
        *(volatile uint8_t*)(K + 0x54) = g_pst_hb[s].sav54; *(volatile uint8_t*)(K + 0x85) = g_pst_hb[s].sav85;
        if (!dead && g_pst_kbc_ok) { ((void (*)(uint64_t))GrFn(0x8455B4))(K); clr = 1; }
    } __except (EXCEPTION_EXECUTE_HANDLER) { }
    PstLog("PRACTICE hold Ki break v2 Boss %c %p: Ki regen K+54 = %u, K+85 = %u restored, KiBreakClear %s (%ld pool writes)", 'A' + s, (void*)a, g_pst_hb[s].sav54, g_pst_hb[s].sav85, clr ? "called" : dead ? "skipped (dead)" : "skipped (bytes differ)", g_pst_hb[s].nV2);
}
static __attribute__((noinline)) void PstHbRelease(int s, int dead, const char* why) {
    const uint64_t a = g_pst_hb[s].a; int ai = -1, back = 0;
    if (a && g_pst_hb[s].v2) PstHbV2Restore(s, dead);
    if (a && !dead) ai = BhAiOn(a);
    if (a && PstHoldAiRestore(g_pst_hb[s].aiOff, ai, dead)) { __try { ((void (*)(uint64_t))GrFn(0x66982C))(a); back = 1; } __except (EXCEPTION_EXECUTE_HANDLER) { } }
    if (a) PstLog("PRACTICE hold Ki break Boss %c %p: released (%s) after %lu ms, %ld timer top-ups, AI %s", 'A' + s, (void*)a, why, GetTickCount() - g_pst_hb[s].t0, g_pst_hb[s].nTop, back ? "back on" : g_pst_hb[s].aiOff ? "left (already on / dead)" : "untouched");
    memset(&g_pst_hb[s], 0, sizeof g_pst_hb[s]);
}
static __attribute__((noinline)) void PstHoldBreak(int s, int on) {
    const uint64_t a = BvActor(s);
    if (g_pst_hb[s].a && g_pst_hb[s].a != a) memset(&g_pst_hb[s], 0, sizeof g_pst_hb[s]);  // slot reused / despawned: never touch the old actor
    if (!a) return;
    uint64_t st = 0, ai = 0, ctrl = 0; int dead = 0, s23 = 0, exh = 0; float kc = 1.0f, km = 0.0f;
    if (!Rd64(a + 0x3A0, &st) || !st || !Rd64(a + 0x3B0, &ai) || !ai || !Rd64(ai + 8, &ctrl) || !ctrl) return;
    __try {
        dead = PstStatusDead(st);
        if (!dead) { s23 = KbState(ai, 0x23); exh = ((uint8_t (*)(uint64_t))GrFn(0x844FE4))(st + 0x98) != 0; kc = *(volatile float*)(st + 0xAC); km = *(volatile float*)(st + 0xB0); }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return; }
    const int nf = BvNfSlot(a), window = nf >= 0 && g_nf[nf].win == 1;
    const int v2 = g_pst.v[PS_HOLD_KI_V2] != 0;
    if (g_pst_hb[s].a == a && g_pst_hb[s].v2 != v2) { PstHbRelease(s, dead, "hold method changed (HoldKiBreakV2)"); return; }  // re-held next tick with the new method
    const int held = g_pst_hb[s].a == a, act = PstHoldBreakStep(on, g_pst_live != 0, dead, PstHoldIsBroken(s23, exh, kc, km, g_pst_hb[s].a == a) && !window, held);
    if (act == PS_HB_NONE) return;
    if (act == PS_HB_RELEASE) { PstHbRelease(s, dead, !on ? (PstBossMatchOn() ? "Boss Match" : "toggle OFF") : dead ? "boss died" : window ? "HP-0 window" : "break ended by the game"); return; }
    const DWORD now = GetTickCount();
    if (act == PS_HB_START) {
        memset(&g_pst_hb[s], 0, sizeof g_pst_hb[s]); g_pst_hb[s].a = a; g_pst_hb[s].t0 = now;
        float t74 = 0, t7c = 0, t1014 = 0; __try { t74 = *(volatile float*)(st + 0x98 + 0x74); t7c = *(volatile float*)(st + 0x98 + 0x7C); t1014 = *(volatile float*)(ctrl + 0x1014); } __except (EXCEPTION_EXECUTE_HANDLER) { }
        g_pst_hb[s].kiLow = kc < 0.0f ? kc : 0.0f;
        if (v2) { __try { g_pst_hb[s].sav54 = *(volatile uint8_t*)(st + 0x98 + 0x54); g_pst_hb[s].sav85 = *(volatile uint8_t*)(st + 0x98 + 0x85); } __except (EXCEPTION_EXECUTE_HANDLER) { memset(&g_pst_hb[s], 0, sizeof g_pst_hb[s]); return; } g_pst_hb[s].v2 = 1; }
        PstLog("PRACTICE hold Ki break%s Boss %c %p: Ki-broken (state23 %d, exhausted %d, Ki %.1f / %.1f, K+74 %.2f K+7C %.2f ctrl+1014 %.2f%s): holding until OFF / death", v2 ? " v2 (Ki pool)" : "", 'A' + s, (void*)a, s23, exh, kc, km, t74, t7c, t1014, v2 ? (g_pst_hb[s].sav54 ? ", regen K+54 on" : ", regen K+54 already off") : "");
    }
    if (g_pst_hb[s].v2) {  // user #23013 method 2: Ki pool held at the floor (see above); the v1 timer / Ki-zero writes below are skipped
        const uint64_t K = st + 0x98; const float floorv = KfEffective(K, KfStock());
        float c = 0, k60 = 0, k58 = 0, k5c = 0; int m = 0;
        __try {
            c = *(volatile float*)(K + 0x14); k60 = *(volatile float*)(K + 0x60); k58 = *(volatile float*)(K + 0x58); k5c = *(volatile float*)(K + 0x5C);
            m = KfFnOk() ? PstHoldV2Writes(c, k60, k58, k5c, floorv) : 0;
            if (m & 1) ((void (*)(uint64_t, float))GrFn(0x2F88D0))(K, floorv);
            if (m & 2) *(volatile float*)(K + 0x60) = floorv;
            if (m & 4) *(volatile float*)(K + 0x58) = 0.0f;
            if (m & 8) *(volatile float*)(K + 0x5C) = 0.0f;
            *(volatile uint8_t*)(K + 0x54) = 0; *(volatile uint8_t*)(K + 0x85) = 1;
        } __except (EXCEPTION_EXECUTE_HANDLER) { return; }
        if (PstHbTop((volatile float*)(K + 0x74))) g_pst_hb[s].nTop++;
        if (m && ++g_pst_hb[s].nV2 <= 3) PstLog("PRACTICE hold Ki break v2 Boss %c %p: floor %.1f, cur %.1f K+60 %.2f K+58 %.2f K+5C %.2f -> writes 0x%X (#%ld)", 'A' + s, (void*)a, floorv, c, k60, k58, k5c, m, g_pst_hb[s].nV2);
    } else {
    // keep the native break from running out: Ki-exhausted countdown (phase 1, else phase 2) and the state-0x23 stun window
    int top = PstHbTop((volatile float*)(st + 0x98 + 0x74));
    if (!top) top = PstHbTop((volatile float*)(st + 0x98 + 0x7C));
    uint64_t bits = 0; if (Rd64(ctrl + 0x1060, &bits) && (bits & (1ull << 0x3A))) top |= PstHbTop((volatile float*)(ctrl + 0x1014));
    if (top) g_pst_hb[s].nTop++;
    // Ki-zero break (the one-hit break on an idle boss is only this): the native regen lifts Ki above 0 within ~0.3 s = 'recovered'; write it back (user #22918)
    if (kc < g_pst_hb[s].kiLow) g_pst_hb[s].kiLow = kc;
    { float want = 0; if (PstHoldKi(kc, g_pst_hb[s].kiLow, &want)) {
        __try { ((void (*)(uint64_t, float))GrFn(0x2F88D0))(st + 0x98, want); } __except (EXCEPTION_EXECUTE_HANDLER) { return; }
        if (++g_pst_hb[s].nKi <= 3) PstLog("PRACTICE hold Ki break Boss %c %p: Ki regen %.1f put back to %.1f (#%ld)", 'A' + s, (void*)a, kc, want, g_pst_hb[s].nKi); } }
    }
    // boss does not act: AI off while held
    if (!g_pst_hb[s].aiOff || now - g_pst_hb[s].tAi >= 100) {
        g_pst_hb[s].tAi = now;
        if (BhAiOn(a) == 1) {
            __try { ((void (*)(uint64_t))GrFn(0x668D74))(a); } __except (EXCEPTION_EXECUTE_HANDLER) { return; }
            if (!g_pst_hb[s].aiOff) { g_pst_hb[s].aiOff = 1; PstLog("PRACTICE hold Ki break Boss %c %p: AI off while held", 'A' + s, (void*)a); }
            else if (++g_pst_hb[s].nAi <= 10) PstLog("PRACTICE hold Ki break Boss %c %p: AI switched back on by the game, off again (#%d)", 'A' + s, (void*)a, g_pst_hb[s].nAi);
        }
    }
}
// Time of day / Weather (user #22942, #38871) are the standalone Nioh3Weather.dll's own settings (its own tab, Nioh3Weather.ini). Training
// keeps no sky copy (#204526) and no relay (2.0.28 layers audit #18): PracticeStat Get / Set answer -1 for PS_TIME_OF_DAY / PS_WEATHER.
static void DrTick(int on); static void DrFail(void);  // darkrealm_game.h
static void BnTick(int live);  // human 2026-12-03 boss HP / Ki numbers (boss_numbers_game.h)
static void BhkTick(int live);  // human 2026-12-03 boss action keyboard shortcuts (boss_hotkeys_game.h)
static void DmgxTick(void);  // boss_ai/boss_hotkeys_game.h
static void AssistCtxTick(void);  // assist_ctx_game.h: the assists as Core ctx keys (Boss Rush records)
static void ReportCtxTick(void);  // training/report_ctx_game.h: report state as Core ctx keys (EngineFix crash report)
#include "../common/ap_status_read.h"
#define N3_ARTS_GAUGE_KEEP
#include "../common/arts_gauge.h"
static uint8_t* PstApgStub(uint8_t* page, int i, void* fn) {  // jmp fn, 16 bytes each
    uint8_t* const s = page + i * 16; uint8_t* p = E_mov_rax(s, (uint64_t)fn); *p++ = 0xFF; *p++ = 0xE0; FlushInstructionCache(GetCurrentProcess(), s, p - s);
    return s;
}
static void PstGlowHook(void) {  // once, the first time one of the switches runs: every place that asks "is an enemy engaged" for the glow and for AP asks us
    static const char* const what[APG_AT_N] = {"start", "end", "instant charge", "status 480D"};
    static int done; if (done) return;
    done = 1;
    const int ok = ApgWatchFind() == 1; uint8_t* const site = (uint8_t*)(B + Grva(0x358EC2) + 5); uint8_t* const s = ok ? NearPage(site) : 0;
    if (!s) { Log("PRACTICE Arts Proficiency: %s: the gauge stays full, the weapon glow only starts in a fight", ok ? "no room for the hook" : "the glow's test was not found on this game version"); return; }
    uint8_t* at[APG_AT_N]; ApgSites(at);  // before the first change: it compares with the game's own calls
    const uintptr_t test = (uintptr_t)g_apg_test;
    if (ApgCallTo(site) != test) Log("PRACTICE Arts Proficiency: another mod changed the glow's test, left alone");
    else if (NfPatchCall(site, test, PstApgStub(s, 0, (void*)ApgGlowTest), "AP glow test")) Log("PRACTICE Arts Proficiency: the weapon glow can start without an enemy (hook at %llX)", (unsigned long long)((uintptr_t)site - B));
    // the same addresses as in ApgSites, written out: what is hooked must be readable here
    uint8_t* const start = (uint8_t*)(B + Grva(0x1A5F3C7) - 0x20); uint8_t* const start202 = (uint8_t*)(B + Grva(0x1A5F3C7) - 0x24);
    uint8_t* const end = (uint8_t*)(B + Grva(0x968A5F) + 5); uint8_t* const charge = (uint8_t*)(B + Grva(0x1A59B60) + 12); uint8_t* const cond = (uint8_t*)(B + Grva(0xA41FF) + 18);
    int on[APG_AT_N] = {0};
    if (at[APG_AT_START] == start) on[APG_AT_START] = NfPatchCall(start, test, PstApgStub(s, 1, (void*)ApgGlowTest), "AP start");
    else if (at[APG_AT_START] == start202) on[APG_AT_START] = NfPatchCall(start202, test, PstApgStub(s, 1, (void*)ApgGlowTest), "AP start");
    if (at[APG_AT_END] == end) on[APG_AT_END] = NfPatchCall(end, test, PstApgStub(s, 2, (void*)ApgEndTest), "AP end");
    if (at[APG_AT_CHARGE] == charge) on[APG_AT_CHARGE] = NfPatchCall(charge, test, PstApgStub(s, 3, (void*)ApgGlowTest), "AP charge");
    if (at[APG_AT_COND] == cond) {
        const uintptr_t was = ApgCallTo(cond); g_apg_cond = (uint8_t (*)(uint64_t, uint32_t, int32_t, int32_t))was;
        on[APG_AT_COND] = NfPatchCall(cond, was, PstApgStub(s, 4, (void*)ApgCond), "status condition");
    }
    for (int i = 0; i < APG_AT_N; ++i) {
        if (on[i]) Log("PRACTICE Arts Proficiency: %s works without an enemy (hook at %llX)", what[i], (unsigned long long)((uintptr_t)at[i] - B));
        else Log("PRACTICE Arts Proficiency: %s: not found on this game version or changed by another mod, it needs a fight", what[i]);
    }
}
static void PstArtsAnswer(uint64_t me, int full, int hold) {  // the answers above, for the player only; and one line that says whether the glow came
    static DWORD t0; static int said; uint64_t ai = 0; const DWORD now = GetTickCount();
    PstGlowHook();
    for (int i = 0; i < 4; ++i) if (g_apg_seen[i].seen == 2) {
        g_apg_seen[i].seen = 3; Log("AP GLOW WATCH: status %X has condition %X (%d, %d)", kApgSeen[i], g_apg_seen[i].cond, g_apg_seen[i].a, g_apg_seen[i].b);
    }
    if (!me || !Rd64(me + 0x3B0, &ai) || !ai) { t0 = 0; ApgAnswer(0, 0, 0, 0); return; }
    if (g_apg_ctrl != ai || now - (DWORD)g_apg_at >= APG_FRESH_MS) t0 = now;
    ApgAnswer(me, ai, full, hold);
    if (!full) return;
    const int on = ApgGlowing(me);
    if (on && !(said & 1)) { said |= 1; Log("PRACTICE Arts Proficiency: the weapon glows (%lu ms after the start)", now - t0); }
    if (!on && !said && now - t0 > 10000) { said |= 2; Log("PRACTICE Arts Proficiency: gauge full for 10 s and no weapon glow yet (weapon put away, or the game's status 480D is missing)"); }
}
static void PstArtsWatch(void) {  // log only, changes only: when the glow's conditions come and go, in any fight, switch on or off
    static int was = -1, lines; float now = 0, max = 0; if (lines >= 300) return;
    const int s = TrModOn() ? ApgWatch(PlayerChar(), &now, &max) : -1;
    if (s == was || s < 0) return;
    was = s; ++lines;
    Log("AP GLOW WATCH: gauge %.0f / %.0f, enemy engaged %s, status 3F78 %s, status 480D %s, glow %s, Arts Proficiency %s (always full %s)", now, max, s & APG_S_ENGAGED ? "yes" : "no", s & APG_S_READY ? "on" : "off",
        s & APG_S_480D ? "on" : "off", s & APG_S_GLOW ? "on" : "off", s & APG_S_AP ? "on" : "off", g_pst.v[PS_AP_FULL] ? "on" : "off");
}
static void PstArtsTick(int live) {  // Arts Proficiency always full / never ends. Off, out of practice or online = not called: the game's own rules at once
    PstArtsWatch();
    static const char* was = ""; static int told; const int any = g_pst.v[PS_AP_FULL] || g_pst.v[PS_AP_HOLD];
    const char* const why = PstApWhy(any, TrModOn(), live, PstBossMatchOn(), any ? N3OnlineRead() : -1); const int ok = !why;
    if (why != was && (any || !was)) {  // switched on and still not running: the log says what is in the way
        if (ok) Log("PRACTICE Arts Proficiency: on (always full / never ends as set)"); else Log("PRACTICE Arts Proficiency: not running, the game's own rules: %s", why);
        told = 0;
    }
    was = why;
    if (!ok) { ApgAnswer(0, 0, 0, 0); return; }
    const uint64_t me = PlayerChar(); const int r = ApgKeep(me, g_pst.v[PS_AP_FULL], g_pst.v[PS_AP_HOLD]);
    if (r >= 0) PstArtsAnswer(me, g_pst.v[PS_AP_FULL], g_pst.v[PS_AP_HOLD]);
    else ApgAnswer(0, 0, 0, 0);
    if (r > 0 && (r & ~told)) { told |= r; Log("PRACTICE Arts Proficiency: gauge%s%s%s (each logged once)", r & APG_FILLED ? " filled" : "", r & APG_WAITING ? " does not drain" : "", r & APG_AP_HELD ? ", time of Arts Proficiency held" : ""); }
}
static void PstTick(void) {
    AssistCtxTick();
    ReportCtxTick();
    const DWORD now = GetTickCount();
    if (now - g_pst_t < 50) return;
    const int dt = g_pst_t ? (int)(now - g_pst_t) : 50; g_pst_t = now;
    // our freezes (the Frames tool's clock_hold, for the Boss Rush clock and the meters' clocks): said every frame by meter_link.h TrMeterLinkTick
    if (GameState() && GameState()[2]) { ApgAnswer(0, 0, 0, 0); __try { BnTick(0); } __except (EXCEPTION_EXECUTE_HANDLER) { } return; }  // loading (#23400: no stale negative Ki meter over a load)
    PstIniPoll();
    PstResetFightTick();
    int live = g_tr.active != 0;
    for (int s = 0; s < N3T_SLOTS && !live; ++s) if (BvActor(s)) live = 1;
    if (live != g_pst_live) { InterlockedExchange(&g_pst_live, live); InterlockedExchange(&g_pst_logs, 0); g_pst_kiSeen = 0; InterlockedExchange(&g_kl_lines, 0); InterlockedExchange(&g_kf_logs, 0); }
    KfRefresh(live);  // user #23013: Training boss Ki structs for the floor hook / KiLog
    __try { BnTick(live); } __except (EXCEPTION_EXECUTE_HANDLER) { }  // human 2026-12-03 boss HP / Ki numbers (read only)
    __try { DmgxTick(); } __except (EXCEPTION_EXECUTE_HANDLER) { }
    __try { BhkTick(live); } __except (EXCEPTION_EXECUTE_HANDLER) { }  // human 2026-12-03 boss action keyboard shortcuts
    if (g_pst.v[PS_PLAYER_INF_SOUL]) PstPlayerSoul();  // pc #57367: everywhere (the Style Meter counts soul core uses itself)
    else memset(g_soul_have, 0, sizeof g_soul_have);
    if (PstPlayerAllowed()) {  // Player menu stats work everywhere offline (not mode-locked to Practice/Boss Match)
        if (g_pst.v[PS_DMG_DEALT] != 100 && !g_hpdmg_hooked) HpDmgHookInstall("damage multipliers (#22389)");
        if (g_pst.v[PS_PLAYER_SPEED] != 100) PstSpdHookInstall();
        if ((g_pst.v[PS_KI_DEALT] != 100 || g_pst.v[PS_DMG_DEALT] != 100) && !g_pst_ki_hooked) PstKiHookInstall();
        if (g_pst.v[PS_PLAYER_INF_NIN]) PstPlayerNin();
        if (g_pst.v[PS_PLAYER_INF_KI]) PstPlayerKi();
    }
    __try { DrTick(g_pst.v[PS_DARK_REALM]); } __except (EXCEPTION_EXECUTE_HANDLER) { DrFail(); }  // human #156969/#156988 Dark Realm whole fight (any live boss, Training or Boss Match; before the !live return)
    PstArtsTick(live);
    if (!live) { memset(g_pst_hb, 0, sizeof g_pst_hb); memset(g_kl, 0, sizeof g_kl); return; }  // user #22918: no session and no Training boss = nothing held (no actor left to touch)
    if ((g_pst.v[PS_DMG_DEALT] != 100 || g_pst.v[PS_DMG_TAKEN] != 100) && !g_hpdmg_hooked) HpDmgHookInstall("damage multipliers (#22389)");
    if (g_pst.v[PS_BOSS_SPEED] != 100 || g_pst.v[PS_PLAYER_SPEED] != 100) PstSpdHookInstall();
    if ((g_pst.v[PS_KI_DEALT] != 100 || g_pst.v[PS_DMG_DEALT] != 100 || g_pst.v[PS_DMG_TAKEN] != 100 || g_pst.v[PS_ONE_HIT_KI] || g_pst.v[PS_KI_LOG]) && !g_pst_ki_hooked) PstKiHookInstall();  // user #22588 (+ #23013 KiLog per-hit lines)
    if (g_pst.v[PS_KI_FLOOR] != 100 && !g_kf_hooked) KfHookInstall();  // user #23013 Ki floor depth (first non-stock value; stays installed, 100 = stock pass-through)
    {   // #43283: Boss Match applies dummy mutations as off. g_pst.v stays the saved preference, so PstSaveThread cannot persist the gate.
        const int drain = PstBossMatchEffective(PS_BOSS_KI_DRAIN, g_pst.v[PS_BOSS_KI_DRAIN], PstBossMatchOn());
        const int holdOn = PstBossMatchEffective(PS_HOLD_KI_BREAK, g_pst.v[PS_HOLD_KI_BREAK], PstBossMatchOn());
        static int bmTold;
        if (PstBossMatchOn() && !bmTold) { bmTold = 1; Log("BOSS MATCH practice gate: HoldKiBreak %d and OneHitKiBreak %d stay saved, applied off", g_pst.v[PS_HOLD_KI_BREAK], g_pst.v[PS_ONE_HIT_KI]); }
        if (!PstBossMatchOn()) bmTold = 0;
        if (drain > 0) for (int s = 0; s < N3T_SLOTS; ++s) PstBossDrain(s, dt);
        for (int s = 0; s < N3T_SLOTS; ++s) if (holdOn || g_pst_hb[s].a) PstHoldBreak(s, holdOn);  // user #22918; on=0 releases a hold left over from Practice
    }
    if (g_pst.v[PS_KI_LOG]) for (int s = 0; s < N3T_SLOTS; ++s) KlTick(s);  // user #23013 (after the hold, so a held tick logs the written values)
}
// Reset fight: returns a bit mask (0 = nothing to do: no Practice session and no Training boss). 1 = boss(es) refilled, 2 = boss position put back queued,
// 4 = player HP + Ki refill queued, 8 = player put back at the Practice start queued.
N3T_API int Nioh3Training_ResetFight(void) {
    int r = 0;
    for (int s = 0; s < N3T_SLOTS && s < BV_SLOTS; ++s) if (SlotAlive(s)) { Nioh3Training_BossVitalsSet(s, BV_REFILL, 0); r |= 1; }
    if (Nioh3Training_ResetBossPos() > 0) r |= 2;  // B10: -1 = EnemyAI missing, nothing was put back
    if (g_tr.active || r) {
        r |= 4;
        if (g_tr.active && g_tr.hasStart) { InterlockedExchange(&g_pst_reset_warp, 1); r |= 8; }
        InterlockedExchange(&g_pst_reset_req, 1);
    }
    Log("RESETFIGHT request from the menu: mask %d (1 boss refill, 2 boss pos, 4 player refill, 8 player pos)", r);
    return r;
}
// C API for Practice pages and Display time/weather rows. what = PS_* (practice_stats.h).
// Get: the value (-1 = bad what). Set: value clamped (PS_PLAYER_INF_KI: -1 flips), persist = save [Practice] in Nioh3Training.ini; returns the new value.
N3T_API int Nioh3Training_PracticeStatGet(int what) {
    if (PstSkyKey(what)) return -1;  // the Weather mod's own settings (no relay); a number without a setting
    return what >= 0 && what < PS_N ? g_pst.v[what] : -1;
}
N3T_API int Nioh3Training_PracticeStatSet(int what, int value, int persist) {
    if (what < 0 || what >= PS_N) return -1;
    if (PstSkyKey(what)) return -1;  // the Weather mod's own settings (no relay); a number without a setting
    if (PstIsToggle(what) && value < 0) value = !g_pst.v[what];
    if (persist) {  // B4: only what the player changed is saved (flag first, so a concurrent disk merge keeps the new value)
        PsyMarkDirty(g_pst_dirty, what);
    }
    const int v = g_pst.v[what] = PstClamp(what, value);
    if (what == PS_PLAYER_INF_KI) g_pst_kiFail = 0, g_pst_kiSeen = 0;
    if (what == PS_DMG_DEALT || what == PS_DMG_TAKEN) InterlockedExchange(&g_pst_dmg_logs, 0);
    if (what == PS_KI_DEALT || what == PS_ONE_HIT_KI) InterlockedExchange(&g_pst_ki_logs, 0);
    if (what == PS_BOSS_KI_DRAIN) for (int s = 0; s < N3T_SLOTS; ++s) g_pst_drainOn[s] = 0;
    if (what == PS_KI_LOG || what == PS_KI_FLOOR) { InterlockedExchange(&g_kl_lines, 0); InterlockedExchange(&g_kf_logs, 0); }
    InterlockedExchange(&g_pst_logs, 0);
    Log("PRACTICE stats: %s -> %d%s", PstKey(what), v, persist ? " (saved to ini)" : "");
    if (persist) { InterlockedIncrement(&g_pst_saving); HANDLE t = CreateThread(0, 0, PstSaveThread, 0, 0, 0); if (t) CloseHandle(t); else InterlockedDecrement(&g_pst_saving); }
    return v;
}
