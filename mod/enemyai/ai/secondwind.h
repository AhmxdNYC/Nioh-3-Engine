// secondwind.h - SECOND WIND (user 2026-12-16 13:39, current rules in SECOND_WIND.md): a regular enemy that drops below HpPct % HP starts a CountdownMs
// countdown. If he is not dead when it ends he turns CURSED (native curse effect kind 0xF), is healed to full HP and Ki, attacks RageAggressionPct % faster and
// deals CurseDamagePct % damage, and stays cursed (a grapple / burst / crit must not nullify it: the suppress bits are cleared every GuardMs). For
// DodgeWindowMs after the curse his first dodge answer to a player attack within 6 m is forced (DodgePct). Purple screen-edge pulse as the tell; silent,
// no gesture (user 2026-12-16 / 12-18). d154 (user 2026-12-21): 50 % PER PACK. When the first enemy of a pack drops below HpPct, the pack (live enemies
// within PackCm of him with no decision yet) rolls once (PackChancePct). Won: the enemy that triggered the roll gets it (he is already below HpPct).
// v3.00.01 RE (CURSE.md): present = bit k in the cared-kinds container at [chr+0x3A0]+0x3768 (flag byte +0x4A, dwords +0x4C) AND NOT the suppress bit in the dwords at
// [chr+0x3A0]+0x2DC0+0x350 (= +0x3110). HP object [chr+0x3A0]+0x38 (cur +0x58 / max +0x50 as ActorHp; setter 0x66C188 -> 0x6F8728). UNPROVEN in game.
#pragma once
#include "secondwind_one.h"
static int g_sw_one;   /* [SecondWind] AlwaysOne, live (ai_master.h) */
static int g_sw_grp;   /* number of the last group decided */
static int g_sw_dmgPct = 125;
static int g_sw_testwin;   /* d75 TEST ONLY (dev ini): TestAlwaysWin = 1 -> every pack roll is won */
static int g_sw_packPct = 50;   /* d154: [SecondWind] PackChancePct - chance per pack */
static int g_sw_on = 1, g_sw_hp = 35, g_sw_countMs = 5000, g_sw_winMs = 1900, g_sw_encCm = 4500, g_sw_resetMs = 15000, g_sw_rage = 300, g_sw_dodgePct = 100, g_sw_packCm = 3000;
static int g_sw_guardMs = 1, g_sw_zeroCnt = 1; static volatile LONG g_sw_guardRun, g_sw_guardFix, g_sw_guardCnt, g_sw_guardLog;
#define SW_N 48
static struct { uint64_t chr, who; int st; DWORD t0, tArm; uint32_t pAct; int dodged; DWORD absent; DWORD noEff, rearmT; int hold; DWORD farT, flapT0; int flapN; int grp, done; } g_sw[SW_N];   // st: 0 none, 1 counting, 2 armed (dodge window), 3 cursed, 4 pack decided: not this one, 5 chosen by a won pack roll: starts below HpPct
static DWORD g_sw_last; static volatile LONG g_sw_cnt, g_sw_dodges; static uint32_t g_sw_rng = 0xC0FFEE11u; static int g_sw_hpbad; static volatile LONG g_sw_reasserts;
static void SwLoadIni(const char* ini) {
    g_sw_on = GetPrivateProfileIntA("SecondWind", "Enable", 1, ini) != 0 && AI_NEED("[SecondWind]", AO_CURSE, AO_SUPPRESS, AO_COUNTER) && Grva(0x78CE2C) && Grva(0x2F88D0); g_sw_guardMs = GetPrivateProfileIntA("SecondWind", "GuardMs", 1, ini); if (g_sw_guardMs < 0) g_sw_guardMs = 0; if (g_sw_guardMs > 20) g_sw_guardMs = 20; g_sw_zeroCnt = GetPrivateProfileIntA("SecondWind", "GuardZeroCounter", 1, ini) != 0; g_sw_hp = GetPrivateProfileIntA("SecondWind", "HpPct", 35, ini);
    g_sw_one = GetPrivateProfileIntA("SecondWind", "AlwaysOne", 0, ini) != 0; if (g_sw_one) Log("SECONDWIND always one per group: ON");
    g_sw_testwin = DevIniInt("SecondWind", "TestAlwaysWin", 0) != 0; if (g_sw_testwin) Log("SECONDWIND TEST OVERRIDE ON (dev ini): every pack roll is won (TestAlwaysWin)");
    g_sw_packPct = GetPrivateProfileIntA("SecondWind", "PackChancePct", 50, ini); if (g_sw_packPct < 0) g_sw_packPct = 0; if (g_sw_packPct > 100) g_sw_packPct = 100;
    g_sw_countMs = GetPrivateProfileIntA("SecondWind", "CountdownMs", 5000, ini); g_sw_winMs = GetPrivateProfileIntA("SecondWind", "DodgeWindowMs", 1900, ini);
    g_sw_packCm = GetPrivateProfileIntA("SecondWind", "PackCm", 3000, ini);
    g_sw_rage = GetPrivateProfileIntA("SecondWind", "RageAggressionPct", 300, ini); g_sw_dmgPct = GetPrivateProfileIntA("SecondWind", "CurseDamagePct", 125, ini); if (g_sw_dmgPct < 100) g_sw_dmgPct = 100; if (g_sw_dmgPct > 400) g_sw_dmgPct = 400;
    g_sw_dodgePct = GetPrivateProfileIntA("SecondWind", "DodgePct", 100, ini);
    g_sw_hp = EcClamp(g_sw_hp, 1, 100); g_sw_countMs = EcClamp(g_sw_countMs, 0, 60000); g_sw_winMs = EcClamp(g_sw_winMs, 0, 20000); g_sw_packCm = EcClamp(g_sw_packCm, 100, 10000); g_sw_rage = EcClamp(g_sw_rage, 100, 1000); g_sw_dodgePct = EcClamp(g_sw_dodgePct, 0, 100);
    g_ga_hold_on = 1; g_pu_on = GetPrivateProfileIntA("SecondWind", "Pulse", 1, ini) != 0; g_pu_ms = GetPrivateProfileIntA("SecondWind", "PulseMs", 1100, ini); if (g_pu_ms < 200) g_pu_ms = 200; if (g_pu_ms > 4000) g_pu_ms = 4000;
    Log("SECONDWIND ini: Enable %d, trigger HP < %d %%, countdown %d ms, dodge window %d ms (dodge %d %%), rage aggression %d %%, damage %d %%, pack = live enemies within %d cm of the first one below the threshold, %d %% per pack (a won roll goes to the enemy that triggered it)", g_sw_on, g_sw_hp, g_sw_countMs, g_sw_winMs, g_sw_dodgePct, g_sw_rage, g_sw_dmgPct, g_sw_packCm, g_sw_packPct);
}
static DWORD SwT(DWORD now) { return now ? now : 1; }   // 0 = "not running"; never ahead of the clock (two frames can share one tick, and now - t must not wrap)
static int SwFind(uint64_t c, int make) {
    int free_ = -1; for (int i = 0; i < SW_N; ++i) { if (g_sw[i].chr == c) return i; if (free_ < 0 && !g_sw[i].chr) free_ = i; }
    if (!make) return -1; if (free_ < 0) { for (int i = 0; i < SW_N; ++i) if (g_sw[i].st == 0 || g_sw[i].st == 1) { free_ = i; break; } } if (free_ < 0) return -1;
    memset(&g_sw[free_], 0, sizeof g_sw[free_]); g_sw[free_].who = ActorWho(c); g_sw[free_].chr = c; return free_;
}
// rage aggression multiplier for group_ai (percent, 100 = none)
static int SwRagePct(uint64_t chr) { if (!g_sw_on) return 100; for (int i = 0; i < SW_N; ++i) if (g_sw[i].chr == chr && (g_sw[i].st == 2 || g_sw[i].st == 3)) return g_sw_rage; return 100; }
// the game's own effect test 78CE2C(chr, kind, &value) for kinds 0..28 as one bit mask (curse kinds: 7, 8, 0xB, 0xE, 0xF)
static __attribute__((noinline)) uint32_t PrEffMask(uint64_t c, uint32_t vals[29]) {
    uint32_t m = 0; uint8_t (*f)(uint64_t, uint32_t, void*) = (uint8_t (*)(uint64_t, uint32_t, void*))GrFn(0x78CE2C);
    __try {
        for (uint32_t k = 0; k < 29; ++k) { uint64_t v[4] = {0, 0, 0, 0}; if (f(c, k, v)) { m |= 1u << k; vals[k] = (uint32_t)v[0]; } else vals[k] = 0; }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0xFFFFFFFFu; }
    return m;
}
static volatile LONG g_sw_relog;
static int SwHeld(uint64_t chr) { for (int i = 0; i < SW_N; ++i) if (g_sw[i].chr == chr && g_sw[i].hold) return 1; return 0; }
static __attribute__((noinline)) int SwSuppressClear(uint64_t chr) {   if (SwHeld(chr)) return 1;   // keep the curse: every tick re-write everything a natural curse holds (flag, cared bit, buff multipliers, suppress cleared); logs what a grapple took away
    __try { uint64_t st = 0; if (!Rd64(chr + 0x3A0, &st) || !st) return 0; volatile uint8_t* flag = (volatile uint8_t*)(st + OFF_CURSE + 0x4A); volatile uint32_t* bits = (volatile uint32_t*)(st + OFF_CURSE + 0x4C); volatile uint32_t* sp = (volatile uint32_t*)(st + OFF_SUPPRESS);
        volatile float* f1 = (volatile float*)(st + OFF_CURSE + 0x24); volatile float* f2 = (volatile float*)(st + OFF_CURSE + 0x2C); volatile float* f3 = (volatile float*)(st + OFF_CURSE + 0x34); volatile uint32_t* w1 = (volatile uint32_t*)(st + OFF_CURSE + 0x3C); volatile uint32_t* w2 = (volatile uint32_t*)(st + OFF_CURSE + 0x48); volatile uint32_t* w3 = (volatile uint32_t*)(st + OFF_CURSE + 0x50);
        int lost = 0; char what[160]; what[0] = 0;
        if (*sp & 0xC000u) { *sp &= ~0xC000u; lost |= 1; strcat(what, " suppress"); }
        if (!(*bits & 0x8000u)) { *bits |= 0x8000u; lost |= 2; strcat(what, " cared-bit"); }
        if (!*flag) { *flag = 1; lost |= 4; strcat(what, " flag"); }
        if (*f1 != 1.25f || *f2 != 0.15f || *f3 != 1.05f || *w1 != 1) { *f1 = 1.25f; *f2 = 0.15f; *f3 = 1.05f; *w1 = 1; lost |= 8; strcat(what, " multipliers"); }
        if ((*w2 & 0x00010101u) != 0x00010101u) { *w2 |= 0x00010101u; lost |= 16; strcat(what, " state-word"); }
        if (!(*w3 & 0x00010000u)) { *w3 |= 0x00010000u; lost |= 32; strcat(what, " state-word-2"); }
        if (lost) { ++g_sw_reasserts; if (InterlockedIncrement(&g_sw_relog) <= 60) Log("SECONDWIND curse re-applied on %p within one tick, the game had taken away:%s (total %ld)", (void*)chr, what, (long)g_sw_reasserts); }
        return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
// d64 guard thread (user 15:38: after a grapple the curse icon came back only 20-30 s later = when the grab state ended; the game rewrites the suppress word every frame while the grab lasts and our 30 Hz tick lost that race).
// A ~1 ms thread clears the suppress bits (kinds 0xE/0xF) and the nullify counter on every cursed second-wind enemy so the icon / buffs never drop out between two frames. Ini: [SecondWind] GuardMs (1..20, 0 = off), GuardZeroCounter (1).

static DWORD WINAPI SwGuardThread(LPVOID x) { (void)x;
    for (;;) { int any = 0; for (int i = 0; i < SW_N; ++i) any |= g_sw_on && (g_sw[i].st == 2 || g_sw[i].st == 3); Sleep(any ? (DWORD)g_sw_guardMs : 30u);   // nobody cursed: 33 looks a second are enough
        for (int i = 0; i < SW_N; ++i) { const uint64_t c = g_sw[i].chr; const int s = g_sw[i].st; if (!g_sw_on || !c || (s != 2 && s != 3) || g_sw[i].hold || ActorWho(c) != g_sw[i].who) continue;
            __try { uint64_t hc = 0, hm = 0; if (!ActorHp(c, &hc, &hm) || hc == 0) continue; uint64_t st = 0; if (!Rd64(c + 0x3A0, &st) || !st) continue;
                volatile uint32_t* sp = (volatile uint32_t*)(st + OFF_SUPPRESS); volatile uint32_t* cnt = (volatile uint32_t*)(st + OFF_COUNTER); volatile uint32_t* bits = (volatile uint32_t*)(st + OFF_CURSE + 0x4C);
                const uint32_t sv = *sp, cv = *cnt;
                if (sv & 0xC000u) { *sp = sv & ~0xC000u; InterlockedIncrement(&g_sw_guardFix); }
                if (g_sw_zeroCnt && cv && cv < 16u) { *cnt = 0; InterlockedIncrement(&g_sw_guardCnt); }
                if (!(*bits & 0x8000u)) *bits |= 0x8000u;
                if (((sv & 0xC000u) || (g_sw_zeroCnt && cv && cv < 16u)) && InterlockedIncrement(&g_sw_guardLog) <= 12) Log("SECONDWIND guard: enemy %p suppress 0x%X counter %u cleared between frames (fixes %ld, counter resets %ld)", (void*)c, sv, cv, (long)g_sw_guardFix, (long)g_sw_guardCnt);
            } __except (EXCEPTION_EXECUTE_HANDLER) {} } }
    return 0;
}
// 2026-12-23 (user 13:15: "curse icon was flickering like crazy"): the icon list of a character (exe+3542BC, rcx, rdx = the list, r8 = &character) leaves the curse icon out while ANY
// bit of the suppress word is set, and during a grapple the game writes the whole word (0xFBFF) again every frame. Clearing it between two frames is a race, so for a cursed second-wind
// enemy the word reads 0 for exactly the time the list is built.
static uint64_t (*o_sw_icons)(uint64_t, uint64_t, uint64_t*); static volatile LONG g_sw_iconN;
static int SwBusy(uint64_t c) { for (int i = 0; i < SW_N; ++i) if (g_sw[i].chr == c && g_sw[i].st >= 1 && g_sw[i].st <= 3) return 1; return 0; }
static int SwIsCursed(uint64_t c) { for (int i = 0; i < SW_N; ++i) if (g_sw[i].chr == c && (g_sw[i].st == 2 || g_sw[i].st == 3)) return 1; return 0; }
static __attribute__((noinline)) volatile uint32_t* SwSupWord(uint64_t* pc) {
    __try { uint64_t c = pc ? *(volatile uint64_t*)pc : 0, st = 0; if (!g_sw_on || !c || !SwIsCursed(c) || !Rd64(c + 0x3A0, &st) || !st) return 0; volatile uint32_t* w = (volatile uint32_t*)(st + OFF_SUPPRESS); return *w ? w : 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static __attribute__((noinline)) uint32_t SwSupSwap(volatile uint32_t* w, uint32_t to, int always) { __try { if (!w) return 0; const uint32_t v = *w; if (always || !v) *w = to; return v; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }
static __attribute__((noinline)) void SwSupBits(uint64_t c) { __try { uint64_t st = 0; if (Rd64(c + 0x3A0, &st) && st) { volatile uint32_t* w = (volatile uint32_t*)(st + OFF_SUPPRESS); if (*w & 0xC000u) *w &= ~0xC000u; } } __except (EXCEPTION_EXECUTE_HANDLER) {} }
static uint64_t h_sw_icons(uint64_t a, uint64_t out, uint64_t* pc) {
    volatile uint32_t* w = SwSupWord(pc); const uint32_t v = SwSupSwap(w, 0, 1); if (v) InterlockedIncrement(&g_sw_iconN);
    const uint64_t r = o_sw_icons(a, out, pc);
    if (v) SwSupSwap(w, v & ~0xC000u, 0);
    return r;
}
static void SwInstall(void) {
    static int tried; if (tried || !g_sw_on) return; tried = 1;
    static AiPat P[1] = {{"48 8B C4 48 89 58 10 48 89 70 18 48 89 78 20 48 89 48 08 55 41 56 41 57 48 8D 68 A1 48 81 EC C0 00 00 00 49 8B 38 45 33 FF"}}; AiFind(P, 1);
    static const uint8_t pro[15] = {0x48,0x8B,0xC4,0x48,0x89,0x58,0x10,0x48,0x89,0x70,0x18,0x48,0x89,0x78,0x20};
    if (P[0].hits != 1 || !AI_HOOK(o_sw_icons, P[0].at, pro, 7, h_sw_icons, "SECONDWIND status icons")) Log("SECONDWIND: status icon list found %d times: the curse icon may flicker during a grapple", P[0].hits);
}
static void SwGuardStart(void) { if (g_sw_guardMs > 0 && InterlockedCompareExchange(&g_sw_guardRun, 1, 0) == 0) { HANDLE t = CreateThread(0, 0, SwGuardThread, 0, 0, 0); if (t) CloseHandle(t); else InterlockedExchange(&g_sw_guardRun, 0); } }
// the curse damage buff: the game's own multiplier fields were never proven to change anything, so the player's incoming damage from a cursed second-wind enemy is scaled here (percent, 100 = none)
static int SwDmgPct(uint64_t chr) { if (!g_sw_on || g_sw_dmgPct == 100) return 100; for (int i = 0; i < SW_N; ++i) if (g_sw[i].chr == chr && (g_sw[i].st == 2 || g_sw[i].st == 3)) return g_sw_dmgPct; return 100; }
static __attribute__((noinline)) int SwCurseOn(uint64_t chr, uint32_t* before, uint32_t* after) {
    uint32_t m1[29], m2[29]; *before = PrEffMask(chr, m1);
    __try {
        uint64_t st = 0; if (!Rd64(chr + 0x3A0, &st) || !st) return 0;
        volatile uint8_t* flag = (volatile uint8_t*)(st + OFF_CURSE + 0x4A); volatile uint32_t* bits = (volatile uint32_t*)(st + OFF_CURSE + 0x4C); volatile uint32_t* sp = (volatile uint32_t*)(st + OFF_SUPPRESS);
        *flag = 1; *bits |= 0x8000u; *sp &= ~0xC000u;
        /* natural-curse values seen in the d59 CURSEDIAG diff of a naturally cursed enemy being nullified (15:00:52): +0x378C 1.25, +0x3794 0.15, +0x379C 1.05, +0x37A4 1, +0x37B0 0x00010101, +0x37B8 byte2 = 1 */
        *(volatile float*)(st + OFF_CURSE + 0x24) = 1.25f; *(volatile float*)(st + OFF_CURSE + 0x2C) = 0.15f; *(volatile float*)(st + OFF_CURSE + 0x34) = 1.05f; *(volatile uint32_t*)(st + OFF_CURSE + 0x3C) = 1; *(volatile uint32_t*)(st + OFF_CURSE + 0x48) = 0x00010101u; *(volatile uint32_t*)(st + OFF_CURSE + 0x50) |= 0x00010000u;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    *after = PrEffMask(chr, m2); return 1;
}
// d69 (user 16:43: "the enemy who got second wind did NOT get his status effect back after a follow-up grapple"): the 2nd grapple made the game REMOVE the curse effect node (CURSE chg mask 0x8000 -> 0 at 16:42:16.535)
// while our fields (flag / cared bit / multipliers) were still written every tick - the game builds the effect node only on the 0 -> 1 EDGE of those fields (the first application started from all-zero fields and the node
// appeared 100 ms later). So: when a cursed second-wind enemy has had no 0x8000 effect for 300 ms, write the fields back to zero for ~100 ms (hold = guard and re-assert paused) and apply the curse again from zero.
static __attribute__((noinline)) void SwCurseOff(uint64_t chr) {
    __try { uint64_t st = 0; if (!Rd64(chr + 0x3A0, &st) || !st) return;
        *(volatile uint8_t*)(st + OFF_CURSE + 0x4A) = 0; *(volatile uint32_t*)(st + OFF_CURSE + 0x4C) &= ~0x8000u;
        *(volatile float*)(st + OFF_CURSE + 0x24) = 0.0f; *(volatile float*)(st + OFF_CURSE + 0x2C) = 0.0f; *(volatile float*)(st + OFF_CURSE + 0x34) = 0.0f; *(volatile uint32_t*)(st + OFF_CURSE + 0x3C) = 0;
        *(volatile uint32_t*)(st + OFF_CURSE + 0x48) &= ~0x00010101u; *(volatile uint32_t*)(st + OFF_CURSE + 0x50) &= ~0x00010000u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
static volatile LONG g_sw_rearms;
/* d84 (user 21:10): the curse must be brand new every visit. Respawn / shrine rest / death / teleport, or leaving the area, ends it: tracked ids of every enemy WE cursed, so a cursed enemy that comes back later is cleansed. With key + handle: another enemy at the same address keeps a curse the game itself gave him (2026-12-22) */
static struct { uint64_t c, who; } g_sw_ever[64]; static int g_sw_everN; static float g_sw_ppos[3]; static int g_sw_pposOk; static uint64_t g_sw_pHpPrev = 1;
static void SwEverAdd(uint64_t c) { int i = 0; while (i < g_sw_everN && g_sw_ever[i].c != c) ++i; if (i == 64) { memmove(g_sw_ever, g_sw_ever + 1, 63 * sizeof g_sw_ever[0]); i = 63; } g_sw_ever[i].c = c; g_sw_ever[i].who = ActorWho(c); if (i == g_sw_everN) ++g_sw_everN; }
static int SwEverTake(uint64_t c) { for (int i = 0; i < g_sw_everN; ++i) if (g_sw_ever[i].c == c) { const int same = g_sw_ever[i].who == ActorWho(c); g_sw_ever[i] = g_sw_ever[--g_sw_everN]; return same; } return 0; }
static void SwEffCheck(int k, DWORD now) {
    const uint64_t c = g_sw[k].chr; if (g_sw[k].st != 3) { g_sw[k].noEff = 0; g_sw[k].hold = 0; return; }
    if (g_sw[k].hold) { if (now - g_sw[k].rearmT >= 100) { uint32_t b = 0, a = 0; SwCurseOn(c, &b, &a); g_sw[k].hold = 0; g_sw[k].noEff = 0; g_sw[k].rearmT = SwT(now); if (InterlockedIncrement(&g_sw_rearms) <= 40) Log("SECONDWIND effect re-created on %p from zero fields (rearm %ld, effect mask now 0x%X)", (void*)c, (long)g_sw_rearms, (unsigned)a); } return; }
    if ((int)(now - g_sw[k].tArm) < 1000) return;
    uint32_t m[29]; const uint32_t em = PrEffMask(c, m);
    { static DWORD dl; static LONG dn; if (now - dl >= 1000 && InterlockedIncrement(&dn) <= 200) { dl = now; Log("SECONDWIND effcheck %p: effect mask 0x%X, noEff %lu, hold %d, rearmT %lu", (void*)c, (unsigned)em, (unsigned long)(g_sw[k].noEff ? now - g_sw[k].noEff : 0), g_sw[k].hold, (unsigned long)(g_sw[k].rearmT ? now - g_sw[k].rearmT : 0)); } }
    if (em & 0x8000u) { g_sw[k].noEff = 0; return; }
    if (!g_sw[k].noEff) { g_sw[k].noEff = SwT(now); return; }
    if (now - g_sw[k].noEff < 300 || (g_sw[k].rearmT && now - g_sw[k].rearmT < 1500)) return;
    /* d86 (user 21:43): the game removed the effect again right after each re-create (log 21:42:43-21:43:02: gone 344-1500 ms, re-created every ~1.5 s) = the curse icon flickering. After 3 removals within 12 s we stop fighting it: curse off once, entry dropped, second wind free for the next pack. */
    if (!g_sw[k].flapT0 || now - g_sw[k].flapT0 > 12000) { g_sw[k].flapT0 = SwT(now); g_sw[k].flapN = 0; }
    if (++g_sw[k].flapN > 3) { g_sw[k].st = 4; SwCurseOff(c); SwEverTake(c); Log("SECONDWIND: the game keeps removing the curse on %p (%d removals in %lu ms): curse ended cleanly instead of flickering (no new roll for him)", (void*)c, g_sw[k].flapN, (unsigned long)(now - g_sw[k].flapT0)); g_sw[k].flapN = 0; g_sw[k].flapT0 = 0; return; }
    g_sw[k].hold = 1; g_sw[k].rearmT = SwT(now); SwCurseOff(c);
    if (InterlockedIncrement(&g_sw_rearms) <= 40) Log("SECONDWIND effect gone on %p for %lu ms (mask 0x%X): fields zeroed, curse re-applied in 100 ms", (void*)c, (unsigned long)(now - g_sw[k].noEff), (unsigned)em);
}
// d72 (user 17:24): second wind also refills Ki to 100 %: clear the Ki ceiling loss (st+0x120) and set current Ki to max with the native KiSetCur 2F88D0(st+0x98, v), read back.
static __attribute__((noinline)) int SwKiFull(uint64_t chr) {
    __try { uint64_t st = 0; if (!Rd64(chr + 0x3A0, &st) || !st) return 0; const float mk = *(volatile float*)(st + 0xB0); if (!(mk > 0.0f)) return 0;
        *(volatile float*)(st + 0x98 + 0x88) = 0.0f; ((void (*)(uint64_t, float))GrFn(0x2F88D0))(st + 0x98, mk); const float back = *(volatile float*)(st + 0xAC);
        Log("SECONDWIND Ki refilled on %p: %.0f / %.0f%s", (void*)chr, back, mk, back > mk - 1.0f ? "" : " - DID NOT STICK"); return back > mk - 1.0f; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
static __attribute__((noinline)) int SwHeal(uint64_t chr, uint64_t mx) {
    (void)mx; const int ok = AiHeal(chr);   // the Bosses tool's hp_set
    SwKiFull(chr); return ok;
}
static uint32_t SwRand(void) { g_sw_rng ^= g_sw_rng << 13; g_sw_rng ^= g_sw_rng >> 17; g_sw_rng ^= g_sw_rng << 5; return g_sw_rng; }
// a player move that has a first hit frame in his file = an attack (same test as ReadPunish)
static int SwPlayerAttack(uint64_t pl, DWORD now32, uint32_t* act) {
    const uint64_t pc = RxCtrl(pl); if (!pc) return 0; const uint32_t a = ActIdOf(pc); *act = a;
    if (a == 0xFFFFFFFFu || a == 0xFFFF) return 0;
    const uint64_t prow = RxRow(pc); uint16_t pmo = 0; if (prow) RxRd16(prow + 0x20, &pmo);
    const int fidx = prow ? RxFileOf(pl, prow, now32) : -1; uint32_t file = fidx >= 0 ? kRxFileKey[fidx] : 0; int fh = file ? DaFirstHitM(file, a, pmo) : -1;
    if (fh < 0 && file != g_da_pfile) fh = DaFirstHitM(g_da_pfile, a, pmo);
    return fh >= 0;
}
static int SwIsHuman(uint64_t c, DWORD now32) { const uint64_t ct = RxCtrl(c), rw = ct ? RxRow(ct) : 0; const int f = rw ? RxFileOf(c, rw, now32) : -1; return f >= 0 && f < RX_NFILES && (kSqFlags[f] & SQF_HUMAN) ? 1 : (f < 0 ? -1 : 0); }
static void ElTrailTick(void);
// the feature or the whole AI overhaul was switched off: nobody stays cursed
static void SwStop(void) { for (int i = 0; i < SW_N; ++i) { const uint64_t c = g_sw[i].chr, w = g_sw[i].who; const int s = g_sw[i].st; if (!c) continue; memset(&g_sw[i], 0, sizeof g_sw[i]);
    if ((s == 2 || s == 3) && ActorWho(c) == w) { SwCurseOff(c); SwEverTake(c); Log("SECONDWIND switched off: curse removed from %p", (void*)c); } } }
// AlwaysOne: the table as the pure rules see it; c = the one asked about (0 = nobody)
static void SwOneTable(SwOneE* e, uint64_t c) {
    for (int i = 0; i < SW_N; ++i) { memset(&e[i], 0, sizeof e[i]); const uint64_t o = g_sw[i].chr; if (!o) continue; uint64_t h = 0, m = 0; e[i].st = g_sw[i].st; e[i].grp = g_sw[i].grp; e[i].done = g_sw[i].done; e[i].live = !ActorHp(o, &h, &m) || h > 0;   // not readable for a moment = still there: never a second one by mistake
        if (c && o != c) { const int d = RxDist(o, c); e[i].near_ = d >= 0 && d <= g_sw_packCm; } } }
static void SwOneFree(void) {   // whoever is open again loses his entry: the next one below HpPct is chosen like the first
    SwOneE e[SW_N]; SwOneTable(e, 0); int last = 0;
    for (int i = 0; i < SW_N; ++i) { if (!SwOneOpen(e, SW_N, i)) continue; if (e[i].grp != last) { last = e[i].grp; Log("SECONDWIND always one: group %d has nobody who turned or is about to: passed on to the next one below %d %%", last, g_sw_hp); } memset(&g_sw[i], 0, sizeof g_sw[i]); } }
static int SwOneJoins(uint64_t c, int* done) { SwOneE e[SW_N]; SwOneTable(e, c); return SwOneJoin(e, SW_N, done); }
static void SwTick(void) {
    ElTrailTick();
    if (!g_sw_on) { SwStop(); return; } SwGuardStart(); SwInstall(); const DWORD now = GetTickCount(); if (now - g_sw_last < 33) return; g_sw_last = now; if (AiLoading()) return;   // 2026-12-28 19:32:00: one began in the frame of the load after his death
    const uint64_t pl = PlayerChar(); if (!pl) { memset(g_sw, 0, sizeof g_sw); return; }
    { uint64_t php = 0, pmx = 0; const int hpok = PlayerHp(&php, &pmx); float pp[3]; int pok = 1; for (int q = 0; q < 3; ++q) pok &= RxRdF(pl + 0x110 + 4 * q, &pp[q]);
      int why = 0; if (hpok && pmx) { if (php == 0 && g_sw_pHpPrev != 0) why = 1; else if (php > 0 && g_sw_pHpPrev == 0) why = 2; g_sw_pHpPrev = php; }
      if (!why && pok && g_sw_pposOk) { const float dx = pp[0] - g_sw_ppos[0], dz = pp[2] - g_sw_ppos[2]; if (dx * dx + dz * dz > 5000.0f * 5000.0f) why = 3; }
      if (pok) { memcpy(g_sw_ppos, pp, sizeof pp); g_sw_pposOk = 1; }
      { static int rest; if (RestNew(&rest)) why = 4; }   // the same enemy at the same address is a new one
      if (why) { int had = 0; for (int i = 0; i < SW_N; ++i) if (g_sw[i].chr) ++had; if (had) Log("SECONDWIND RESET (%s): every second-wind entry cleared, cursed enemies lose the curse when seen, next encounter is brand new", why == 1 ? "player died" : why == 2 ? "player respawned" : why == 4 ? "you rested" : "player teleported > 50 m (shrine / load)"); memset(g_sw, 0, sizeof g_sw); } }
    for (int i = 0; i < SW_N; ++i) if (g_sw[i].chr && ActorWho(g_sw[i].chr) != g_sw[i].who) memset(&g_sw[i], 0, sizeof g_sw[i]);   // gone, another character stands at that address
    uint64_t list[RX_LIST_GUARD]; int n = RxNear(list, RX_LIST_GUARD - SW_N, pl, 6000);   // the enemies around you, and whoever has an entry, wherever he is
    { int any = 0; for (int i = 0; i < SW_N; ++i) any |= g_sw[i].chr != 0; if (any) { uint64_t all[RX_LIST_GUARD]; const int na = RxList(all, RX_LIST_GUARD), n0 = n; for (int i = 0; i < SW_N; ++i) { const uint64_t c = g_sw[i].chr; if (!c) continue; int in = 0; for (int j = 0; j < n0 && !in; ++j) in = list[j] == c; for (int j = 0; j < na && !in; ++j) if (all[j] == c) { list[n++] = c; in = 1; } } } }
    uint32_t pAct = 0; int pAtk = -1; if (g_sw_one) SwOneFree();
    for (int i = 0; i < SW_N; ++i) if (g_sw[i].chr && (g_sw[i].st == 2 || g_sw[i].st == 3)) { uint64_t hc = 0, hm = 0; if (ActorHp(g_sw[i].chr, &hc, &hm) && hc > 0) { if (!g_sw[i].hold) SwSupBits(g_sw[i].chr); SwEffCheck(i, now); SwSuppressClear(g_sw[i].chr); } }   /* every tick, whatever the enemy is doing (grabbed, staggered, off the list). First the suppress bits, then the look, then everything else: the game sets the word every frame of a grapple, and a look before that read "no effect" and re-created the curse every 1.5 s. The cared bit is written after the look, so a curse the game really took away is still seen */
    for (int i = 0; i < n; ++i) {
        const uint64_t c = list[i]; if (!RxAliveEnemy(c, pl)) continue; const int d = RxDist(c, pl);
        int k = SwFind(c, 0);
        if (k < 0 && SwEverTake(c)) { uint64_t hc = 0, hm = 0; if (ActorHp(c, &hc, &hm) && hc > 0) { SwCurseOff(c); Log("SECONDWIND: enemy %p was cursed by an earlier second wind: curse removed, he is a normal enemy again", (void*)c); } }
        { const int kk = SwFind(c, 0); if (kk >= 0 && (g_sw[kk].st == 2 || g_sw[kk].st == 3)) { if (d > 5000) { if (!g_sw[kk].farT) g_sw[kk].farT = SwT(now); else if (now - g_sw[kk].farT > 8000) { g_sw[kk].st = 4; /* first: the guard thread puts the curse back on whoever is marked cursed */ SwCurseOff(c); SwEverTake(c); Log("SECONDWIND: cursed enemy %p left behind (%d cm for 8 s): curse removed (no new roll for him)", (void*)c, d); continue; } } else g_sw[kk].farT = 0; } }
        if (k >= 0 && (g_sw[k].st == 2 || g_sw[k].st == 3)) SwSuppressClear(c);
        uint64_t cur = 0, mx = 0; if (!ActorHp(c, &cur, &mx)) continue;
        if (!mx || cur > mx || mx > 50000000ull) { if (!g_sw_hpbad++) Log("SECONDWIND: implausible HP read (cur %llu max %llu) - HP offsets on v3 wrong?", cur, mx); continue; }
        const int below = g_sw_pHpPrev > 0 && cur > 0 && cur * 100ull < mx * (uint64_t)g_sw_hp;
        if (k < 0 && below && !g_ai_run && !DaIsBoss(c) && !RxSkip(c, now)) {   /* d154: first of his pack below the threshold -> ONE roll for the whole pack; never a boss or one of our elites (DaIsBoss) */
            if (g_sw_one) { int done = 0; const int g = SwOneJoins(c, &done); if (g) { k = SwFind(c, 1); if (k >= 0) { g_sw[k].st = 4; g_sw[k].grp = g; g_sw[k].done = done; Log("SECONDWIND always one: enemy %p belongs to group %d, %s", (void*)c, g, done ? "which had its one" : "where another one is about to turn"); } continue; } }
            k = SwFind(c, 1); if (k < 0) continue; if (++g_sw_grp < 1) g_sw_grp = 1;
            uint64_t mem[16]; int pm = 0; mem[pm++] = c;
            for (int j = 0; j < n && pm < 16; ++j) { const uint64_t o = list[j]; if (o == c || !RxAliveEnemy(o, pl) || SwFind(o, 0) >= 0 || DaIsBoss(o) || RxSkip(o, now)) continue; const int dd = RxDist(o, c); if (dd >= 0 && dd <= g_sw_packCm) mem[pm++] = o; }
            const int won = SwWon(g_sw_one, g_sw_testwin, g_sw_one || g_sw_testwin ? 0 : SwRand(), g_sw_packPct); const int pick = won ? 0 : -1;   /* the one being fought: a random bystander was rarely ever brought below HpPct (2026-12-21 log: 1 curse from 5 won rolls) */
            for (int q = 0; q < pm; ++q) { const int kk = q == 0 ? k : SwFind(mem[q], 1); if (kk >= 0) { g_sw[kk].st = q == pick ? 5 : 4; g_sw[kk].grp = g_sw_grp; } }
            Log("SECONDWIND pack roll (%d %%%s): enemy %p HP %llu / %llu below %d %%, pack of %d -> %s", g_sw_packPct, g_sw_one ? ", always one: won" : g_sw_testwin ? ", TEST: always won" : "", (void*)c, cur, mx, g_sw_hp, pm, won ? "WON, he gets it" : "no second wind for this pack");
        }
        if (k >= 0 && g_sw[k].st == 5) {   /* chosen by a won pack roll: starts when his own HP is below the threshold */
            if (cur == 0) { g_sw[k].chr = 0; g_sw[k].st = 0; continue; }
            if (!below) continue;
            g_sw[k].st = 1; g_sw[k].t0 = now;
            Log("SECONDWIND start: enemy %p HP %llu / %llu (%d %%), countdown %d ms", (void*)c, cur, mx, (int)(cur * 100 / mx), g_sw_countMs);
            continue;
        }
        if (k < 0) continue;
        if (g_sw[k].st == 4) { if (cur == 0) { g_sw[k].chr = 0; g_sw[k].st = 0; } continue; }
        if (g_sw[k].st == 1) {
            if (cur == 0) { Log("SECONDWIND countdown ended: enemy %p died", (void*)c); g_sw[k].st = 0; g_sw[k].chr = 0; continue; }
            if (now - g_sw[k].t0 >= (DWORD)g_sw_countMs) {
                InterlockedIncrement(&g_sw_cnt);
                uint32_t b = 0, a = 0; const int okc = SwCurseOn(c, &b, &a); SwEverAdd(c); const int okh = SwHeal(c, mx); uint64_t c2 = 0, m2 = 0; ActorHp(c, &c2, &m2);
                const int hum = SwIsHuman(c, now);
                for (int q = 0; q < SW_N; ++q) if (g_sw[q].chr && g_sw[k].grp && g_sw[q].grp == g_sw[k].grp) g_sw[q].done = 1;   /* this group had its one */
                if (g_sw_one) Log("SECONDWIND always one: enemy %p turned for group %d, nobody else of it", (void*)c, g_sw[k].grp);
                PulseFire("second wind"); g_sw[k].st = 2; g_sw[k].tArm = now + (DWORD)g_sw_winMs; g_sw[k].dodged = 0; if (pAtk < 0) pAtk = SwPlayerAttack(pl, now, &pAct); g_sw[k].pAct = pAct;
                Log("SECONDWIND CURSED: enemy %p (%s) curse-write %d (effect mask 0x%X -> 0x%X), heal %d (HP %llu / %llu), rage %d %%, damage %d %%", (void*)c, hum > 0 ? "human" : hum == 0 ? "yokai" : "unknown type", okc, b, a, okh, c2, m2, g_sw_rage, g_sw_dmgPct);
            }
            continue;
        }
        if (g_sw[k].st == 2) {
            if (cur == 0) { g_sw[k].chr = 0; g_sw[k].st = 0; continue; }
            if (now >= g_sw[k].tArm) { g_sw[k].st = 3; SwHeal(c, mx); Log("SECONDWIND: enemy %p window over, topped up to full HP, cursed and aggressive", (void*)c); continue; }
            if (!g_sw[k].dodged) {
                if (pAtk < 0) pAtk = SwPlayerAttack(pl, now, &pAct); else if (!pAct) { SwPlayerAttack(pl, now, &pAct); }
                if (pAtk > 0 && pAct != g_sw[k].pAct && d >= 0 && d <= 600) {
                    g_sw[k].dodged = 1; const int f = RxFileOf(c, RxRow(RxCtrl(c)), now);
                    if ((int)(SwRand() % 100u) < g_sw_dodgePct && f >= 0) {
                        uint32_t id = RpnDodgePick(c, f, SwRand()); if (!id) id = SqCancelPick(f, SwRand()); int ok = 0;   // 2026-12-22: his own dodge from the full list first
                        if (id) { const uint64_t ctrl = RxCtrl(c); if (ctrl) { __try { *(volatile uint32_t*)(ctrl + 0xA00) = 0; *(volatile uint32_t*)(ctrl + 0x9FC) = 0; } __except (EXCEPTION_EXECUTE_HANDLER) {} } const uint64_t br = RxBrain(c); if (br) GaHoldSet(br, 0, (uint64_t)GetTickCount64()); g_ga_free_c = c; ok = RpnForce(c, id); g_ga_free_c = 0; if (ok) FrcClaim(c, FRC_PRI_PUNISH, now); }   /* a dodge that also counts as an attack needs no turn here (3 of 7 were refused, 2026-12-26) */
                        InterlockedIncrement(&g_sw_dodges);
                        Log("SECONDWIND DODGE: player attack 0x%X at %d cm in the dodge window -> step 0x%X %s", pAct, d, id, ok ? "forced" : id ? "refused (a grab, or no move of his)" : "- no step in his file");
                    }
                }
            }
        }
        if (g_sw[k].st == 3 && cur == 0) { g_sw[k].chr = 0; g_sw[k].st = 0; }
    }
    for (int i = 0; i < SW_N; ++i) if (g_sw[i].chr) { int found = 0; for (int j = 0; j < n; ++j) if (list[j] == g_sw[i].chr) { found = 1; break; }
        if (found) g_sw[i].absent = 0; else if (g_sw[i].st == 2 || g_sw[i].st == 3) { if (!g_sw[i].absent) g_sw[i].absent = SwT(now); else if (now - g_sw[i].absent > 90000) { g_sw[i].chr = 0; g_sw[i].st = 0; } }   /* a cursed enemy that drops out of the list (grab, streaming) keeps its entry for 90 s: the curse persists */
        else { g_sw[i].chr = 0; g_sw[i].st = 0; } }
}
