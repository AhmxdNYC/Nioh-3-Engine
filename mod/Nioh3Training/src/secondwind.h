// secondwind.h - SECOND WIND (user 2026-12-16 13:39): a regular enemy that drops below HpPct % HP starts a countdown. If he is not dead when it ends he turns
// CURSED (native curse effect kind 0xF), is healed to full, performs one of the player's gestures as the tell, and stays cursed (a grapple / burst / crit must not
// nullify it: the suppress bits are cleared every tick). While the gesture lasts, a player attack at him cancels it and he dodges (forced step, 100 %).
// d154 (user 2026-12-21): 50 % PER PACK. When the first enemy of a pack drops below HpPct, the pack (live enemies within PackCm of him with no decision yet)
// rolls once (PackChancePct, default 50). Won: one random pack member is chosen and gets it when HIS HP drops below HpPct. Two packs = two rolls.
// v3.00.01 RE (CURSE.md): present = bit k in the cared-kinds container at [chr+0x3A0]+0x3768 (flag byte +0x4A, dwords +0x4C) AND NOT the suppress bit in the dwords at
// [chr+0x3A0]+0x2DC0+0x350 (= +0x3110). HP object [chr+0x3A0]+0x38 (cur +0x58 / max +0x50 as ActorHp; setter 0x66C188 -> 0x6F8728). UNPROVEN in game.
#pragma once
static int g_sw_dmgPct = 125, g_sw_yokaiPool = 0;
static int g_sw_drpool;   /* [SecondWind] DarkRealmPool: 1 = SetCharacterTokoyami (boss-sized realm - NOT the small yokai pool, default 0) */
static int g_sw_testwin;   /* d75 TEST ONLY (dev ini): TestAlwaysWin = 1 -> every pack roll is won */
static int g_sw_packPct = 50;   /* d154: [SecondWind] PackChancePct - chance per pack */
static const uint32_t kSwGest[] = {0xDEFF, 0x1726, 0x69DB, 0x2744, 0xB808, 0x4395, 0xD26E, 0x2279};   /* d154: the gesture ids the removed EnemyTaunt used (player gestures; [SecondWind] Gesture) */
static uint32_t g_sw_snd; static int g_sw_sndlog = 1, g_sw_beep = 1;   /* d72: [SecondWind] SoundId (SE id played at the curse, 0 = none), SoundLog (log every distinct SE id the game plays, to find the encounter-start sound) */
static int g_sw_on = 1, g_sw_hp = 35, g_sw_countMs = 5000, g_sw_winMs = 1900, g_sw_encCm = 4500, g_sw_resetMs = 15000, g_sw_rage = 300, g_sw_taunt = 1, g_sw_hg = 1, g_sw_dodgePct = 100, g_sw_packCm = 3000;
static int g_sw_guardMs = 1, g_sw_zeroCnt = 1; static volatile LONG g_sw_guardRun, g_sw_guardFix, g_sw_guardCnt, g_sw_guardLog;
#define SW_N 48
static struct { uint64_t chr; int st; DWORD t0, tArm; uint32_t pAct; int dodged; DWORD absent; DWORD noEff, rearmT; int hold; uint32_t gid; int gseen, greq; DWORD gT, farT, flapT0; int flapN; } g_sw[SW_N];   // st: 0 none, 1 counting, 2 armed (gesture window), 3 cursed, 4 pack decided: not this one, 5 chosen by a won pack roll: waits for HpPct
static DWORD g_sw_last; static volatile LONG g_sw_cnt, g_sw_dodges; static uint32_t g_sw_rng = 0xC0FFEE11u; static int g_sw_hpbad; static volatile LONG g_sw_reasserts;
static void SwLoadIni(const char* ini) {
    g_sw_on = GetPrivateProfileIntA("SecondWind", "Enable", 1, ini) != 0; g_sw_guardMs = GetPrivateProfileIntA("SecondWind", "GuardMs", 1, ini); if (g_sw_guardMs < 0) g_sw_guardMs = 0; if (g_sw_guardMs > 20) g_sw_guardMs = 20; g_sw_zeroCnt = GetPrivateProfileIntA("SecondWind", "GuardZeroCounter", 1, ini) != 0; g_sw_hp = GetPrivateProfileIntA("SecondWind", "HpPct", 35, ini);
    g_sw_drpool = GetPrivateProfileIntA("SecondWind", "DarkRealmPool", 0, ini) != 0;
    g_sw_testwin = DevIniInt("SecondWind", "TestAlwaysWin", 0) != 0; if (g_sw_testwin) Log("SECONDWIND TEST OVERRIDE ON (dev ini): every pack roll is won (TestAlwaysWin)");
    g_sw_packPct = GetPrivateProfileIntA("SecondWind", "PackChancePct", 50, ini); if (g_sw_packPct < 0) g_sw_packPct = 0; if (g_sw_packPct > 100) g_sw_packPct = 100;
    g_sw_snd = (uint32_t)GetPrivateProfileIntA("SecondWind", "SoundId", 0, ini); g_sw_beep = GetPrivateProfileIntA("SecondWind", "SoundBeep", 1, ini) != 0; g_sw_sndlog = GetPrivateProfileIntA("SecondWind", "SoundLog", 1, ini) != 0;
    g_sw_countMs = GetPrivateProfileIntA("SecondWind", "CountdownMs", 5000, ini); g_sw_winMs = GetPrivateProfileIntA("SecondWind", "GestureWindowMs", 1900, ini);
    g_sw_packCm = GetPrivateProfileIntA("SecondWind", "PackCm", 3000, ini);
    g_sw_hg = GetPrivateProfileIntA("SecondWind", "HumanGestureAtCountdown", 1, ini) != 0; g_sw_rage = GetPrivateProfileIntA("SecondWind", "RageAggressionPct", 300, ini); g_sw_yokaiPool = GetPrivateProfileIntA("SecondWind", "YokaiPoolForce", 0, ini); g_sw_dmgPct = GetPrivateProfileIntA("SecondWind", "CurseDamagePct", 125, ini); if (g_sw_dmgPct < 100) g_sw_dmgPct = 100; if (g_sw_dmgPct > 400) g_sw_dmgPct = 400; g_sw_taunt = GetPrivateProfileIntA("SecondWind", "Gesture", 1, ini) != 0;
    g_sw_dodgePct = GetPrivateProfileIntA("SecondWind", "DodgePct", 100, ini);
    g_ga_hold_on = 1; g_pu_on = GetPrivateProfileIntA("SecondWind", "Pulse", 1, ini) != 0; g_pu_ms = GetPrivateProfileIntA("SecondWind", "PulseMs", 1100, ini); if (g_pu_ms < 200) g_pu_ms = 200; if (g_pu_ms > 4000) g_pu_ms = 4000;
    Log("SECONDWIND ini: Enable %d, trigger HP < %d %%, countdown %d ms, gesture %d (window %d ms, dodge %d %%), rage aggression %d %%, pack = live enemies within %d cm of the first one below the threshold, %d %% per pack (one random member of a won pack gets it when his HP drops below the threshold)", g_sw_on, g_sw_hp, g_sw_countMs, g_sw_taunt, g_sw_winMs, g_sw_dodgePct, g_sw_rage, g_sw_packCm, g_sw_packPct);
}
static int SwFind(uint64_t c, int make) {
    int free_ = -1; for (int i = 0; i < SW_N; ++i) { if (g_sw[i].chr == c) return i; if (free_ < 0 && !g_sw[i].chr) free_ = i; }
    if (!make) return -1; if (free_ < 0) { for (int i = 0; i < SW_N; ++i) if (g_sw[i].st == 0 || g_sw[i].st == 1) { free_ = i; break; } } if (free_ < 0) return -1;
    memset(&g_sw[free_], 0, sizeof g_sw[free_]); g_sw[free_].chr = c; return free_;
}
// rage aggression multiplier for group_ai (percent, 100 = none)
static int SwRagePct(uint64_t chr) { for (int i = 0; i < SW_N; ++i) if (g_sw[i].chr == chr && (g_sw[i].st == 2 || g_sw[i].st == 3)) return g_sw_rage; return 100; }
static volatile LONG g_sw_relog;
static int SwHeld(uint64_t chr) { for (int i = 0; i < SW_N; ++i) if (g_sw[i].chr == chr && g_sw[i].hold) return 1; return 0; }
static __attribute__((noinline)) int SwSuppressClear(uint64_t chr) {   if (SwHeld(chr)) return 1;   // keep the curse: every tick re-write everything a natural curse holds (flag, cared bit, buff multipliers, suppress cleared); logs what a grapple took away
    __try { uint64_t st = 0; if (!Rd64(chr + 0x3A0, &st) || !st) return 0; volatile uint8_t* flag = (volatile uint8_t*)(st + 0x3768 + 0x4A); volatile uint32_t* bits = (volatile uint32_t*)(st + 0x3768 + 0x4C); volatile uint32_t* sp = (volatile uint32_t*)(st + 0x3110);
        volatile float* f1 = (volatile float*)(st + 0x378C); volatile float* f2 = (volatile float*)(st + 0x3794); volatile float* f3 = (volatile float*)(st + 0x379C); volatile uint32_t* w1 = (volatile uint32_t*)(st + 0x37A4); volatile uint32_t* w2 = (volatile uint32_t*)(st + 0x37B0); volatile uint32_t* w3 = (volatile uint32_t*)(st + 0x37B8);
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
    for (;;) { Sleep((DWORD)g_sw_guardMs);
        for (int i = 0; i < SW_N; ++i) { const uint64_t c = g_sw[i].chr; const int s = g_sw[i].st; if (!c || (s != 2 && s != 3) || g_sw[i].hold) continue;
            __try { uint64_t hc = 0, hm = 0; if (!ActorHp(c, &hc, &hm) || hc == 0) continue; uint64_t st = 0; if (!Rd64(c + 0x3A0, &st) || !st) continue;
                volatile uint32_t* sp = (volatile uint32_t*)(st + 0x3110); volatile uint32_t* cnt = (volatile uint32_t*)(st + 0x3168); volatile uint32_t* bits = (volatile uint32_t*)(st + 0x3768 + 0x4C);
                const uint32_t sv = *sp, cv = *cnt;
                if (sv & 0xC000u) { *sp = sv & ~0xC000u; InterlockedIncrement(&g_sw_guardFix); }
                if (g_sw_zeroCnt && cv && cv < 16u) { *cnt = 0; InterlockedIncrement(&g_sw_guardCnt); }
                if (!(*bits & 0x8000u)) *bits |= 0x8000u;
                if (((sv & 0xC000u) || (g_sw_zeroCnt && cv && cv < 16u)) && InterlockedIncrement(&g_sw_guardLog) <= 12) Log("SECONDWIND guard: enemy %p suppress 0x%X counter %u cleared between frames (fixes %ld, counter resets %ld)", (void*)c, sv, cv, (long)g_sw_guardFix, (long)g_sw_guardCnt);
            } __except (EXCEPTION_EXECUTE_HANDLER) {} } }
    return 0;
}
static void SwGuardStart(void) { if (g_sw_guardMs > 0 && InterlockedCompareExchange(&g_sw_guardRun, 1, 0) == 0) CreateThread(0, 0, SwGuardThread, 0, 0, 0); }
// the curse damage buff: the game's own multiplier fields were never proven to change anything, so the player's incoming damage from a cursed second-wind enemy is scaled here (percent, 100 = none)
static int SwDmgPct(uint64_t chr) { if (!g_sw_on || g_sw_dmgPct == 100) return 100; for (int i = 0; i < SW_N; ++i) if (g_sw[i].chr == chr && (g_sw[i].st == 2 || g_sw[i].st == 3)) return g_sw_dmgPct; return 100; }
static __attribute__((noinline)) int SwCurseOn(uint64_t chr, uint32_t* before, uint32_t* after) {
    uint32_t m1[29], m2[29]; *before = PrEffMask(chr, m1);
    __try {
        uint64_t st = 0; if (!Rd64(chr + 0x3A0, &st) || !st) return 0;
        volatile uint8_t* flag = (volatile uint8_t*)(st + 0x3768 + 0x4A); volatile uint32_t* bits = (volatile uint32_t*)(st + 0x3768 + 0x4C); volatile uint32_t* sp = (volatile uint32_t*)(st + 0x3110);
        *flag = 1; *bits |= 0x8000u; *sp &= ~0xC000u;
        /* natural-curse values seen in the d59 CURSEDIAG diff of a naturally cursed enemy being nullified (15:00:52): +0x378C 1.25, +0x3794 0.15, +0x379C 1.05, +0x37A4 1, +0x37B0 0x00010101, +0x37B8 byte2 = 1 */
        *(volatile float*)(st + 0x378C) = 1.25f; *(volatile float*)(st + 0x3794) = 0.15f; *(volatile float*)(st + 0x379C) = 1.05f; *(volatile uint32_t*)(st + 0x37A4) = 1; *(volatile uint32_t*)(st + 0x37B0) = 0x00010101u; *(volatile uint32_t*)(st + 0x37B8) |= 0x00010000u;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    *after = PrEffMask(chr, m2); return 1;
}
// d69 (user 16:43: "the enemy who got second wind did NOT get his status effect back after a follow-up grapple"): the 2nd grapple made the game REMOVE the curse effect node (CURSE chg mask 0x8000 -> 0 at 16:42:16.535)
// while our fields (flag / cared bit / multipliers) were still written every tick - the game builds the effect node only on the 0 -> 1 EDGE of those fields (the first application started from all-zero fields and the node
// appeared 100 ms later). So: when a cursed second-wind enemy has had no 0x8000 effect for 300 ms, write the fields back to zero for ~100 ms (hold = guard and re-assert paused) and apply the curse again from zero.
static __attribute__((noinline)) void SwCurseOff(uint64_t chr) {
    __try { uint64_t st = 0; if (!Rd64(chr + 0x3A0, &st) || !st) return;
        *(volatile uint8_t*)(st + 0x3768 + 0x4A) = 0; *(volatile uint32_t*)(st + 0x3768 + 0x4C) &= ~0x8000u;
        *(volatile float*)(st + 0x378C) = 0.0f; *(volatile float*)(st + 0x3794) = 0.0f; *(volatile float*)(st + 0x379C) = 0.0f; *(volatile uint32_t*)(st + 0x37A4) = 0;
        *(volatile uint32_t*)(st + 0x37B0) &= ~0x00010101u; *(volatile uint32_t*)(st + 0x37B8) &= ~0x00010000u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
static volatile LONG g_sw_rearms;
/* d84 (user 21:10): the curse must be brand new every visit. Respawn / shrine rest / death / teleport, or leaving the area, ends it: tracked ids of every enemy WE cursed, so a cursed enemy that comes back later is cleansed. */
static uint64_t g_sw_ever[64]; static int g_sw_everN; static float g_sw_ppos[3]; static int g_sw_pposOk; static uint64_t g_sw_pHpPrev = 1;
static void SwEverAdd(uint64_t c) { for (int i = 0; i < g_sw_everN; ++i) if (g_sw_ever[i] == c) return; if (g_sw_everN < 64) g_sw_ever[g_sw_everN++] = c; else { memmove(g_sw_ever, g_sw_ever + 1, 63 * sizeof(uint64_t)); g_sw_ever[63] = c; } }
static int SwEverTake(uint64_t c) { for (int i = 0; i < g_sw_everN; ++i) if (g_sw_ever[i] == c) { g_sw_ever[i] = g_sw_ever[--g_sw_everN]; return 1; } return 0; }
static void SwEffCheck(int k, DWORD now) {
    const uint64_t c = g_sw[k].chr; if (g_sw[k].st != 3) { g_sw[k].noEff = 0; g_sw[k].hold = 0; return; }
    if (g_sw[k].hold) { if (now - g_sw[k].rearmT >= 100) { uint32_t b = 0, a = 0; SwCurseOn(c, &b, &a); g_sw[k].hold = 0; g_sw[k].noEff = 0; g_sw[k].rearmT = now | 1; if (InterlockedIncrement(&g_sw_rearms) <= 40) Log("SECONDWIND effect re-created on %p from zero fields (rearm %ld, effect mask now 0x%X)", (void*)c, (long)g_sw_rearms, (unsigned)a); } return; }
    if ((int)(now - g_sw[k].tArm) < 1000) return;
    uint32_t m[29]; const uint32_t em = PrEffMask(c, m);
    { static DWORD dl; static LONG dn; if (now - dl >= 1000 && InterlockedIncrement(&dn) <= 200) { dl = now; Log("SECONDWIND effcheck %p: effect mask 0x%X, noEff %lu, hold %d, rearmT %lu", (void*)c, (unsigned)em, (unsigned long)(g_sw[k].noEff ? now - g_sw[k].noEff : 0), g_sw[k].hold, (unsigned long)(g_sw[k].rearmT ? now - g_sw[k].rearmT : 0)); } }
    if (em & 0x8000u) { g_sw[k].noEff = 0; return; }
    if (!g_sw[k].noEff) { g_sw[k].noEff = now | 1; return; }
    if (now - g_sw[k].noEff < 300 || (g_sw[k].rearmT && now - g_sw[k].rearmT < 1500)) return;
    /* d86 (user 21:43): the game removed the effect again right after each re-create (log 21:42:43-21:43:02: gone 344-1500 ms, re-created every ~1.5 s) = the curse icon flickering. After 3 removals within 12 s we stop fighting it: curse off once, entry dropped, second wind free for the next pack. */
    if (!g_sw[k].flapT0 || now - g_sw[k].flapT0 > 12000) { g_sw[k].flapT0 = now | 1; g_sw[k].flapN = 0; }
    if (++g_sw[k].flapN > 3) { SwCurseOff(c); SwEverTake(c); Log("SECONDWIND: the game keeps removing the curse on %p (%d removals in %lu ms): curse ended cleanly instead of flickering (no new roll for him)", (void*)c, g_sw[k].flapN, (unsigned long)(now - g_sw[k].flapT0)); g_sw[k].st = 4; g_sw[k].flapN = 0; g_sw[k].flapT0 = 0; return; }
    g_sw[k].hold = 1; g_sw[k].rearmT = now | 1; SwCurseOff(c);
    if (InterlockedIncrement(&g_sw_rearms) <= 40) Log("SECONDWIND effect gone on %p for %lu ms (mask 0x%X): fields zeroed, curse re-applied in 100 ms", (void*)c, (unsigned long)(now - g_sw[k].noEff), (unsigned)em);
}
// d72 (user 17:24): second wind also refills Ki to 100 %: clear the Ki ceiling loss (st+0x120) and set current Ki to max with the native KiSetCur 2F88D0(st+0x98, v), read back.
static __attribute__((noinline)) int SwKiFull(uint64_t chr) {
    __try { uint64_t st = 0; if (!Rd64(chr + 0x3A0, &st) || !st) return 0; const float mk = *(volatile float*)(st + 0xB0); if (!(mk > 0.0f)) return 0;
        *(volatile float*)(st + 0x98 + 0x88) = 0.0f; ((void (*)(uint64_t, float))(B + Grva(0x2F88D0)))(st + 0x98, mk); const float back = *(volatile float*)(st + 0xAC);
        Log("SECONDWIND Ki refilled on %p: %.0f / %.0f%s", (void*)chr, back, mk, back > mk - 1.0f ? "" : " - DID NOT STICK"); return back > mk - 1.0f; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
// d73 (user 17:48: "we don't care about a move, just that a pool forms on second wind"): the yokai pool IS the Dark Realm (Tokoyami) sphere. The proven native
// 9BB02C SetCharacterTokoyami(chr, enable, force) is what a boss's own enter event 0xEA calls (darkrealm_game.h, proven for bosses): it builds the realm sphere around the
// character. The 'Shot::CreateShotObjectBurnTokoyoArea' lead (command 1007) was the wrong one: its only script is a map gadget. IsCharacterTokoyami = 9BB014.
static int AbActorRealm(uint64_t actor);   /* autobind_game.h */
static __attribute__((noinline)) void SwPool(uint64_t c, int hum) {
    if (hum == 1 || !g_sw_drpool) return;   /* humans have no realm; the boss-sized realm is off (user 18:02) */
    int r = -2; __try { r = AbActorRealm(c); } __except (EXCEPTION_EXECUTE_HANDLER) { r = -2; }
    if (r == 0) { Log("SECONDWIND pool: %p has no Dark Realm in its action data, no pool", (void*)c); return; }
    int was = -1, now_ = -1, ok = 1;
    __try { was = ((uint8_t (*)(uint64_t))(B + Grva(0x9BB014)))(c) != 0; ((void (*)(uint64_t, uint8_t, uint8_t))(B + Grva(0x9BB02C)))(c, 1, 0); now_ = ((uint8_t (*)(uint64_t))(B + Grva(0x9BB014)))(c) != 0; } __except (EXCEPTION_EXECUTE_HANDLER) { ok = 0; }
    Log("SECONDWIND pool: SetCharacterTokoyami(%p, on) action-data realm %d, sphere before %d, after %d%s", (void*)c, r, was, now_, ok ? "" : " - FAULTED");
}
static __attribute__((noinline)) int SwHeal(uint64_t chr, uint64_t mx) {
    int ok = 0; __try { uint64_t st = 0; if (!Rd64(chr + 0x3A0, &st) || !st) return 0; ((void (*)(uint64_t, uint64_t))(B + Grva(0x66C188)))(st + 0x38, mx); ok = 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    SwKiFull(chr); return ok;
}
// d72 sound: Sound::PlaySE2D (script command 797, handler 4932BC) reads the SE id then calls 4933E8(id). Hooked (image RVA 4933E8, v3.00.01 only, prologue checked)
// so every distinct SE id the game plays is logged with its time (find the encounter-start sound: note the clock time, read the id from the log), and SwPlaySe(id) plays one.
static void* g_se_orig; static volatile LONG g_se_n; static uint32_t g_se_seen[1024];
static volatile int g_se2_ok;
static const uint32_t kSeMenu[] = {0x37C97538, 0xA17D528A, 0x1FC29C89, 0x7119BCD6, 0x1B769381, 0x824C88, 0xD54FC370, 0x1F3E04CF, 0x21CB3104, 0xB1511B65, 0xE0B027E6, 0x4E16D4C5, 0x1BEE88FF, 0x2B315E9D, 0x4858B69E, 0x3E168442, 0x5723D317, 0xF0650A69, 0xD33E9BC6, 0x5CD306CF, 0x8AFBE852, 0x9749EBE0, 0x717, 0x9CC747F9, 0x4BA66F7A, 0xDD3CA284, 0x1E0EC918, 0x65D686E6, 0x7DD04DC2, 0x1C128654, 0x90EEF942, 0x4ED5CAEC, 0x302351DA, 0x96E2CAA1, 0x5387FB83, 0x2B9D993C, 0xCAC49872, 0x277AEB3, 0xBCC4CFAA, 0x8FA19AA2, 0xE0BA79B3};
static DWORD g_se_last[1024]; static volatile LONG g_se_all;
static void SeDetour(uint32_t id) {
    /* d79 (user 20:10: the sounds offered were all main-menu sounds): log EVERY play of a non-menu SE (same id again after 400 ms), with its clock time, so the id of any in-game cue (e.g. an enemy noticing you) can be read from the log. Menu ids stay first-play only. */
    if (g_sw_sndlog && !g_se2_ok) {
        int k; for (k = 0; k < g_se_n && k < 1024; ++k) if (g_se_seen[k] == id) break;
        const DWORD now = GetTickCount(); int menu = 0; for (unsigned q = 0; q < sizeof kSeMenu / sizeof kSeMenu[0]; ++q) if (kSeMenu[q] == id) { menu = 1; break; }
        if (k == g_se_n && g_se_n < 1024) { g_se_seen[g_se_n] = id; g_se_last[g_se_n] = now; ++g_se_n; Log("SOUND first play of SE id %u (0x%X)%s", id, id, menu ? " [menu]" : ""); }
        else if (k < g_se_n && !menu && now - g_se_last[k] > 400 && InterlockedIncrement(&g_se_all) <= 4000) { g_se_last[k] = now; Log("SOUND again SE id %u (0x%X)", id, id); }
    }
    ((void (*)(uint32_t))g_se_orig)(id);
}
static DWORD WINAPI SwBeepThread(LPVOID u) { (void)u; Beep(660, 90); Beep(990, 90); Beep(1320, 220); return 0; }
static void SwPlaySe(uint32_t id);
/* d77 (user 19:37: no sound at second wind): SoundId 0 played nothing and the game's 'noticed' SE id is not known yet. Cue = the game SE when SoundId is set, else (SoundBeep 1) a rising three-note beep on its own thread, so it always sounds. */
static void SwCue(void) { } /* d81 (user 20:28): no sound at second wind. Beep and sound hooks removed. */
static void SwPlaySe(uint32_t id) { if (!id) return; __try { ((void (*)(uint32_t))(B + Gv(0x4933E8)))(id); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("SOUND: playing SE %u faulted", id); } }

/* d80 (user 20:20: the wanted cue was not logged - it does not go through PlaySE2D): hook the shared sound-post function 0x4934C8 (rcx = sound manager, rdx = &{id, aux}, r8, r9) that the 2D path,
 the 3D script path (call at 4932A7), 4934B6 and the native callers F0CD97 / 2B3B4BD all use, and log every non-menu play with its caller (image offset) and time. */
static void* g_se2_orig; static uint32_t g_se2_seen[1024]; static DWORD g_se2_last[1024]; static volatile LONG g_se2_n, g_se2_all;
static uint64_t SeDet2(uint64_t mgr, uint32_t* idp, uint64_t a3, uint64_t a4) {
    if (g_sw_sndlog) { uint32_t id = 0, aux = 0; __try { id = idp[0]; aux = idp[1]; } __except (EXCEPTION_EXECUTE_HANDLER) {}
        const uint64_t ra = (uint64_t)__builtin_return_address(0); const DWORD now = GetTickCount(); int menu = 0;
        for (unsigned q = 0; q < sizeof kSeMenu / sizeof kSeMenu[0]; ++q) if (kSeMenu[q] == id) { menu = 1; break; }
        int k; for (k = 0; k < g_se2_n && k < 1024; ++k) if (g_se2_seen[k] == id) break;
        if (k == g_se2_n && g_se2_n < 1024) { g_se2_seen[g_se2_n] = id; g_se2_last[g_se2_n] = now; ++g_se2_n; Log("SOUND play id %u (0x%X) aux %u from +%llX%s [first]", id, id, aux, (unsigned long long)(ra - B), menu ? " [menu]" : ""); }
        else if (k < g_se2_n && !menu && now - g_se2_last[k] > 150 && InterlockedIncrement(&g_se2_all) <= 6000) { g_se2_last[k] = now; Log("SOUND play id %u (0x%X) aux %u from +%llX", id, id, aux, (unsigned long long)(ra - B)); } }
    return ((uint64_t (*)(uint64_t, uint32_t*, uint64_t, uint64_t))g_se2_orig)(mgr, idp, a3, a4);
}
static void Se2Install(void) {
    static int done; if (done) return; done = 1;
    uint8_t* site = (uint8_t*)(B + Gv(0x4934C8)); static const uint8_t pro[15] = {0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x70, 0x10, 0x48, 0x89, 0x78, 0x18};
    if (memcmp(site, pro, 15)) { Log("SOUND hook 2: prologue at 4934C8 differs, not hooked"); return; }
    uint8_t* tr = (uint8_t*)VirtualAlloc(0, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE); if (!tr) return;
    memcpy(tr, pro, 15); const uint8_t j[] = {0xFF, 0x25, 0, 0, 0, 0}; const uint64_t back = (uint64_t)site + 15; memcpy(tr + 15, j, 6); memcpy(tr + 21, &back, 8);
    FlushInstructionCache(GetCurrentProcess(), tr, 64); g_se2_orig = tr;
    DWORD old; if (!VirtualProtect(site, 16, PAGE_EXECUTE_READWRITE, &old)) return;
    uint8_t patch[15]; memset(patch, 0x90, sizeof patch); patch[0] = 0x48; patch[1] = 0xB8; const uint64_t d = (uint64_t)SeDet2; memcpy(patch + 2, &d, 8); patch[10] = 0xFF; patch[11] = 0xE0;
    memcpy(site, patch, 15); VirtualProtect(site, 16, old, &old); FlushInstructionCache(GetCurrentProcess(), site, 15); g_se2_ok = 1;
    Log("SOUND hook 2 installed at image 4934C8 (shared sound post: every 2D / 3D / native sound), non-menu sounds logged with caller");
}
static void SeInstall(void) {
    static int done; if (done) return; done = 1;
    uint8_t* site = (uint8_t*)(B + Gv(0x4933E8)); static const uint8_t pro[17] = {0x48, 0x83, 0xEC, 0x28, 0x33, 0xC0, 0x89, 0x4C, 0x24, 0x38, 0x48, 0x8B, 0x0D};
    if (memcmp(site, pro, 13)) { Log("SOUND hook: prologue at 4933E8 differs (other game build), not hooked"); return; }
    int32_t disp; memcpy(&disp, site + 13, 4); const uint64_t target = (uint64_t)site + 17 + (int64_t)disp;
    uint8_t* tr = (uint8_t*)VirtualAlloc(0, 128, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE); if (!tr) return;
    int p = 0; memcpy(tr + p, pro, 10); p += 10;                                       /* sub rsp,28; xor eax,eax; mov [rsp+38],ecx */
    tr[p++] = 0x48; tr[p++] = 0xB8; memcpy(tr + p, &target, 8); p += 8; tr[p++] = 0x48; tr[p++] = 0x8B; tr[p++] = 0x08;   /* mov rax,imm64; mov rcx,[rax] (was mov rcx,[rip+d]) */
    const uint8_t j[] = {0xFF, 0x25, 0, 0, 0, 0}; const uint64_t back = (uint64_t)site + 17; memcpy(tr + p, j, 6); p += 6; memcpy(tr + p, &back, 8); p += 8;
    FlushInstructionCache(GetCurrentProcess(), tr, 128); g_se_orig = tr;
    DWORD old; if (!VirtualProtect(site, 17, PAGE_EXECUTE_READWRITE, &old)) return;
    uint8_t patch[17]; memset(patch, 0x90, sizeof patch); patch[0] = 0x48; patch[1] = 0xB8; const uint64_t d = (uint64_t)SeDetour; memcpy(patch + 2, &d, 8); patch[10] = 0xFF; patch[11] = 0xE0;
    memcpy(site, patch, 17); VirtualProtect(site, 17, old, &old); FlushInstructionCache(GetCurrentProcess(), site, 17);
    Log("SOUND hook installed at image 4933E8 (Sound::PlaySE2D play call), SoundId %d, SoundLog %d", g_sw_snd, g_sw_sndlog);
}
static uint32_t SwRand(void) { g_sw_rng ^= g_sw_rng << 13; g_sw_rng ^= g_sw_rng >> 17; g_sw_rng ^= g_sw_rng << 5; return g_sw_rng; }
// a player move that has a first hit frame in his file = an attack (same test as ReadPunish)
static int SwPlayerAttack(uint64_t pl, DWORD now32, uint32_t* act) {
    const uint64_t pc = RxCtrl(pl); if (!pc) return 0; const uint32_t a = ((uint32_t (*)(uint64_t))(B + Grva(0x358528)))(pc); *act = a;
    if (a == 0xFFFFFFFFu || a == 0xFFFF) return 0;
    const uint64_t prow = RxRow(pc); uint16_t pmo = 0; if (prow) RxRd16(prow + 0x20, &pmo);
    const int fidx = prow ? RxFileOf(pl, prow, now32) : -1; uint32_t file = fidx >= 0 ? kRxFileKey[fidx] : 0; int fh = file ? DaFirstHitM(file, a, pmo) : -1;
    if (fh < 0 && file != g_da_pfile) fh = DaFirstHitM(g_da_pfile, a, pmo);
    return fh >= 0;
}
static int SwIsHuman(uint64_t c, DWORD now32) { const uint64_t ct = RxCtrl(c), rw = ct ? RxRow(ct) : 0; const int f = rw ? RxFileOf(c, rw, now32) : -1; return f >= 0 && f < RX_NFILES && (kSqFlags[f] & SQF_HUMAN) ? 1 : (f < 0 ? -1 : 0); }
static void ElTrailTick(void);
#include "vanishdiag.h"
#include "shotcap.h"
static void SwTick(void) {
    ElTrailTick(); VdTick();
    if (!g_sw_on) return; ScInstall(); SwGuardStart(); const DWORD now = GetTickCount(); if (now - g_sw_last < 33) return; g_sw_last = now;
    const uint64_t pl = PlayerChar(); if (!pl) { memset(g_sw, 0, sizeof g_sw); return; }
    { uint64_t php = 0, pmx = 0; const int hpok = PlayerHp(&php, &pmx); float pp[3]; int pok = 1; for (int q = 0; q < 3; ++q) pok &= RxRdF(pl + 0x110 + 4 * q, &pp[q]);
      int why = 0; if (hpok && pmx) { if (php == 0 && g_sw_pHpPrev != 0) why = 1; else if (php > 0 && g_sw_pHpPrev == 0) why = 2; g_sw_pHpPrev = php; }
      if (!why && pok && g_sw_pposOk) { const float dx = pp[0] - g_sw_ppos[0], dz = pp[2] - g_sw_ppos[2]; if (dx * dx + dz * dz > 5000.0f * 5000.0f) why = 3; }
      if (pok) { memcpy(g_sw_ppos, pp, sizeof pp); g_sw_pposOk = 1; }
      if (why) { int had = 0; for (int i = 0; i < SW_N; ++i) if (g_sw[i].chr) ++had; if (had) Log("SECONDWIND RESET (%s): every second-wind entry cleared, cursed enemies lose the curse when seen, next encounter is brand new", why == 1 ? "player died" : why == 2 ? "player respawned" : "player teleported > 50 m (shrine / load)"); memset(g_sw, 0, sizeof g_sw); } }
    uint64_t list[RX_LIST_GUARD]; const int n = RxList(list, RX_LIST_GUARD);
    uint32_t pAct = 0; int pAtk = -1;
    for (int i = 0; i < SW_N; ++i) if (g_sw[i].chr && (g_sw[i].st == 2 || g_sw[i].st == 3)) { uint64_t hc = 0, hm = 0; if (ActorHp(g_sw[i].chr, &hc, &hm) && hc > 0) { SwEffCheck(i, now); SwSuppressClear(g_sw[i].chr); } }   /* every tick, whatever the enemy is doing (grabbed, staggered, off the list) */
    for (int i = 0; i < n; ++i) {
        const uint64_t c = list[i]; if (!RxAliveEnemy(c, pl)) continue; const int d = RxDist(c, pl);
        int k = SwFind(c, 0);
        if (SwFind(c, 0) < 0 && SwEverTake(c)) { uint64_t hc = 0, hm = 0; if (ActorHp(c, &hc, &hm) && hc > 0) { SwCurseOff(c); Log("SECONDWIND: enemy %p was cursed by an earlier second wind: curse removed, he is a normal enemy again", (void*)c); } }
        { const int kk = SwFind(c, 0); if (kk >= 0 && (g_sw[kk].st == 2 || g_sw[kk].st == 3)) { if (d > 5000) { if (!g_sw[kk].farT) g_sw[kk].farT = now | 1; else if (now - g_sw[kk].farT > 8000) { SwCurseOff(c); SwEverTake(c); g_sw[kk].st = 4; Log("SECONDWIND: cursed enemy %p left behind (%d cm for 8 s): curse removed (no new roll for him)", (void*)c, d); continue; } } else g_sw[kk].farT = 0; } }
        if (k >= 0 && (g_sw[k].st == 2 || g_sw[k].st == 3)) SwSuppressClear(c);
        uint64_t cur = 0, mx = 0; if (!ActorHp(c, &cur, &mx)) continue;
        if (!mx || cur > mx || mx > 50000000ull) { if (!g_sw_hpbad++) Log("SECONDWIND: implausible HP read (cur %llu max %llu) - HP offsets on v3 wrong?", cur, mx); continue; }
        const int below = cur > 0 && cur * 100ull < mx * (uint64_t)g_sw_hp;
        if (k < 0 && below && !RxHasBossBar(c) && !RxSkip(c, now)) {   /* d154: first of his pack below the threshold -> ONE roll for the whole pack */
            k = SwFind(c, 1); if (k < 0) continue;
            uint64_t mem[16]; int pm = 0; mem[pm++] = c;
            for (int j = 0; j < n && pm < 16; ++j) { const uint64_t o = list[j]; if (o == c || !RxAliveEnemy(o, pl) || SwFind(o, 0) >= 0 || RxHasBossBar(o) || RxSkip(o, now)) continue; const int dd = RxDist(o, c); if (dd >= 0 && dd <= g_sw_packCm) mem[pm++] = o; }
            const int won = g_sw_testwin || (int)(SwRand() % 100u) < g_sw_packPct; const int pick = won ? (int)(SwRand() % (uint32_t)pm) : -1;
            for (int q = 0; q < pm; ++q) { const int kk = q == 0 ? k : SwFind(mem[q], 1); if (kk >= 0) g_sw[kk].st = q == pick ? 5 : 4; }
            Log("SECONDWIND pack roll (%d %%%s): enemy %p HP %llu / %llu below %d %%, pack of %d -> %s", g_sw_packPct, g_sw_testwin ? ", TEST: always won" : "", (void*)c, cur, mx, g_sw_hp, pm, won ? (pick == 0 ? "WON, he is the one" : "WON, another pack member is the one (gets it below the threshold)") : "no second wind for this pack");
            if (won && pick > 0) Log("SECONDWIND pack roll: chosen enemy %p", (void*)mem[pick]);
        }
        if (k >= 0 && g_sw[k].st == 5) {   /* chosen by a won pack roll: starts when his own HP is below the threshold */
            if (cur == 0) { g_sw[k].chr = 0; g_sw[k].st = 0; continue; }
            if (!below) continue;
            g_sw[k].st = 1; g_sw[k].t0 = now;
            Log("SECONDWIND start: enemy %p HP %llu / %llu (%d %%), countdown %d ms", (void*)c, cur, mx, (int)(cur * 100 / mx), g_sw_countMs);
            g_sw[k].gid = 0; g_sw[k].gseen = 0; g_sw[k].greq = 0;
            if (g_sw_hg && SwIsHuman(c, now) > 0) { const uint32_t id = 0x1726u; const uint64_t ctrl = RxCtrl(c); if (ctrl) { __try { *(volatile uint32_t*)(ctrl + 0xA00) = id; g_sw[k].gid = id; g_sw[k].greq = 1; } __except (EXCEPTION_EXECUTE_HANDLER) {} } Log("SECONDWIND countdown gesture: human %p requested 0x%X (the player whistle, the one gesture proven to play on a human)", (void*)c, g_sw[k].gid); }
            continue;
        }
        if (k < 0) continue;
        if (g_sw[k].st == 4) { if (cur == 0) { g_sw[k].chr = 0; g_sw[k].st = 0; } continue; }
        if (g_sw[k].st == 1) {
            if (cur == 0) { Log("SECONDWIND countdown ended: enemy %p died", (void*)c); g_sw[k].st = 0; g_sw[k].chr = 0; continue; }
            if (g_sw[k].gid) { const uint64_t ctrl = RxCtrl(c); uint32_t cg = 0; if (ctrl) { __try { cg = *(volatile uint32_t*)(ctrl + 0x9FC); } __except (EXCEPTION_EXECUTE_HANDLER) {} }
                if (cg && !g_sw[k].gseen) { g_sw[k].gseen = 1; g_sw[k].gT = now; Log("SECONDWIND countdown gesture PLAYING: enemy %p gesture 0x%X after %lu ms", (void*)c, cg, (unsigned long)(now - g_sw[k].t0)); }
                else if (!g_sw[k].gseen && g_sw[k].greq == 1 && now - g_sw[k].t0 >= 2000) { g_sw[k].greq = 2; if (ctrl) { __try { *(volatile uint32_t*)(ctrl + 0xA00) = g_sw[k].gid; } __except (EXCEPTION_EXECUTE_HANDLER) {} } Log("SECONDWIND countdown gesture: not playing after 2 s, requested again (once)"); } }
            /* d83: the 20:37 log showed the whistle starting (act 0x4EBE) and the Pressure REVERSAL 0x4E85 replacing it 49 ms later: own the enemy while the gesture runs (request .. 2.6 s, or 1.5 s after it started) so no other forced move cuts it */
            if (g_sw[k].gid && now - g_sw[k].t0 < 2600 && (!g_sw[k].gseen || now - g_sw[k].gT < 1500)) FrcClaim(c, FRC_PRI_PUNISH, now);
            if (now - g_sw[k].t0 >= (DWORD)g_sw_countMs) {
                InterlockedIncrement(&g_sw_cnt);
                uint32_t b = 0, a = 0; const int okc = SwCurseOn(c, &b, &a); SwEverAdd(c); const int okh = SwHeal(c, mx); SwCue(); uint64_t c2 = 0, m2 = 0; ActorHp(c, &c2, &m2);
                const int hum = SwIsHuman(c, now); int okg = 0; SwPool(c, hum);
                if (g_sw_taunt && hum != 0) { const uint64_t ctrl = RxCtrl(c); if (ctrl) { const uint32_t id = kSwGest[SwRand() % (uint32_t)(sizeof kSwGest / sizeof kSwGest[0])]; __try { *(volatile uint32_t*)(ctrl + 0xA00) = id; okg = (int)id; } __except (EXCEPTION_EXECUTE_HANDLER) {} } const uint64_t br = RxBrain(c); if (br) GaHoldSet(br, (uint64_t)GetTickCount64() + (uint64_t)g_sw_winMs, (uint64_t)GetTickCount64()); }
                if (hum == 0) {   // yokai: put down a pool. Log evidence (d60, Gaki file 125 key 4F99765F): 0x4E35 follows the Ki-out stagger 0xFA6 (phase 0 -> 2) and appears in 7 pool-flagged vs 1 unflagged recent-act lists
                    const int pf = RxFileOf(c, RxRow(RxCtrl(c)), now); const uint32_t pk = (pf >= 0 && pf < RX_NFILES) ? kRxFileKey[pf] : 0u; const uint32_t pid = (g_sw_yokaiPool && pk == 0x4F99765Fu) ? 0x4E35u : 0u; int pok = 0;
                    if (pid) { const uint64_t ctrl = RxCtrl(c); if (ctrl) { __try { *(volatile uint32_t*)(ctrl + 0xA00) = 0; *(volatile uint32_t*)(ctrl + 0x9FC) = 0; } __except (EXCEPTION_EXECUTE_HANDLER) {} } const uint64_t br = RxBrain(c); if (br) GaHoldSet(br, 0, (uint64_t)GetTickCount64()); pok = RpnForce(c, pid); if (pok) FrcClaim(c, FRC_PRI_PUNISH, now); }
                    Log("SECONDWIND yokai pool: enemy %p file %d key %08X -> %s", (void*)c, pf, pk, pid ? (pok ? "forced pool action 0x4E35" : "force FAULTED") : g_sw_yokaiPool ? "no known pool action for this yokai type yet" : "pool forcing is off ([SecondWind] YokaiPoolForce=0): the pool-creating step is not proven");
                }
                PulseFire("second wind"); g_sw[k].st = 2; g_sw[k].tArm = now + (DWORD)g_sw_winMs; g_sw[k].dodged = 0; if (pAtk < 0) pAtk = SwPlayerAttack(pl, now, &pAct); g_sw[k].pAct = pAct;
                Log("SECONDWIND CURSED: enemy %p (%s) curse-write %d (effect mask 0x%X -> 0x%X), heal %d (HP %llu / %llu), gesture 0x%X, rage %d %%", (void*)c, hum > 0 ? "human" : hum == 0 ? "yokai: no gesture" : "unknown type", okc, b, a, okh, c2, m2, okg, g_sw_rage);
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
                        const uint32_t id = SqCancelPick(f, SwRand()); int ok = 0;
                        if (id) { const uint64_t ctrl = RxCtrl(c); if (ctrl) { __try { *(volatile uint32_t*)(ctrl + 0xA00) = 0; *(volatile uint32_t*)(ctrl + 0x9FC) = 0; } __except (EXCEPTION_EXECUTE_HANDLER) {} } const uint64_t br = RxBrain(c); if (br) GaHoldSet(br, 0, (uint64_t)GetTickCount64()); ok = RpnForce(c, id); if (ok) FrcClaim(c, FRC_PRI_PUNISH, now); }
                        InterlockedIncrement(&g_sw_dodges);
                        Log("SECONDWIND DODGE: player attack 0x%X at %d cm during the gesture -> gesture cancelled, step 0x%X %s", pAct, d, id, ok ? "forced" : id ? "FAULTED" : "- no step in his file");
                    }
                }
            }
        }
        if (g_sw[k].st == 3 && cur == 0) { g_sw[k].chr = 0; g_sw[k].st = 0; }
    }
    for (int i = 0; i < SW_N; ++i) if (g_sw[i].chr) { int found = 0; for (int j = 0; j < n; ++j) if (list[j] == g_sw[i].chr) { found = 1; break; }
        if (found) g_sw[i].absent = 0; else if (g_sw[i].st == 2 || g_sw[i].st == 3) { if (!g_sw[i].absent) g_sw[i].absent = now | 1; else if (now - g_sw[i].absent > 90000) { g_sw[i].chr = 0; g_sw[i].st = 0; } }   /* a cursed enemy that drops out of the list (grab, streaming) keeps its entry for 90 s: the curse persists */
        else { g_sw[i].chr = 0; g_sw[i].st = 0; } }
}
