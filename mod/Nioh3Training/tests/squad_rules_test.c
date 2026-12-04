// squad_rules_test.c - [SquadRules] pure logic, no game: motion kinds, generated move lists and flags, move choice (shared files
// only force moves the enemy used itself), tunnel-vision streak, same-direction dodges, angles, rolls and cooldowns.
// Uses the real src/squad_rules.h with RX_PURE_ONLY (game side excluded).
// Build: zig cc -target x86_64-windows-gnu -O0 -fms-extensions -Xclang -fasync-exceptions tests/squad_rules_test.c -o squad_rules_test.exe
//    or on Linux: gcc -O0 -I<dir with tools_ce/linux_windows_shim.h as windows.h> tests/squad_rules_test.c -lm
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#undef NDEBUG
#include <assert.h>
static uintptr_t B = 0;
#define N3T_API
static char g_dir[MAX_PATH] = ".";
static int FakeWritePPS(const char* a, const char* k, const char* v, const char* f) { (void)a; (void)k; (void)v; (void)f; return 1; }
#define WritePrivateProfileStringA FakeWritePPS
static unsigned FakeGPPS(const char* a, const char* k, const char* d, char* out, unsigned n, const char* f) { (void)a; (void)k; (void)f; snprintf(out, n, "%s", d); return 0; }
#define GetPrivateProfileStringA FakeGPPS
static void Log(const char* fmt, ...) { (void)fmt; }
static uintptr_t Grva(uintptr_t rva) { (void)rva; return 0; }
static uint64_t PlayerChar(void) { return 0; }
static uint64_t g_fake_now = 1000;
#define GetTickCount64() g_fake_now
#define HOOK_SET(slot, rva, ncopy, detour) assert(!"no install in this test")
#define RX_PURE_ONLY
#include "../src/squad_rules.h"
#include "../src/observe.h"

static RxLearnTab T;
static int F(const char* k) { return RxFileByKey((uint32_t)strtoul(k, 0, 16)); }

int main(void) {
    int dir = 0;
    // 1. motion kinds (FINDINGS 17f, katana player logs): dodges 1080-1083 / 1090-1093 and s020-s023, guard s06x / s08x (s 2-4)
    assert(SqMotionKind(1080, &dir) == SQ_MK_DODGE && dir == 0);
    assert(SqMotionKind(1093, &dir) == SQ_MK_DODGE && dir == 3);
    assert(SqMotionKind(2020, &dir) == SQ_MK_DODGE && dir == 0 && SqMotionKind(3022, &dir) == SQ_MK_DODGE && dir == 2);
    assert(SqMotionKind(2061, &dir) == SQ_MK_GUARD && SqMotionKind(2084, &dir) == SQ_MK_GUARD && SqMotionKind(4089, &dir) == SQ_MK_GUARD);
    assert(SqMotionKind(1061, &dir) == SQ_MK_NONE && SqMotionKind(2100, &dir) == SQ_MK_NONE && SqMotionKind(1084, &dir) == SQ_MK_NONE);
    assert(SqMotionKind(30020, &dir) == SQ_MK_NONE && SqMotionKind(0, &dir) == SQ_MK_NONE);   // hit reactions are not dodges
    // 2. generated data: flags and lists (index = reactions file index)
    const int spear = F("EEB022BC"), kat = F("C36664C0"), yasha = F("30B3D498"), dog = F("404C06A6"), mermaid = F("D90DF1E5");
    assert(spear >= 0 && kat >= 0 && yasha >= 0 && dog >= 0 && mermaid >= 0);
    assert((SqFlags(kat) & SQF_SHARED) && (SqFlags(kat) & SQF_HUMAN) && !(SqFlags(kat) & SQF_YOKAI));
    assert((SqFlags(yasha) & SQF_YOKAI) && !(SqFlags(yasha) & SQF_SHARED));
    assert((SqFlags(dog) & SQF_BEAST) && (SqFlags(mermaid) & SQF_MERMAID) && SqFlags(-1) == 0);
    { const SqMove* m; const int n = SqList(SQ_B_GRAB, spear, &m); assert(n > 0 && SqFind(SQ_B_GRAB, spear, 0x1730));
      for (int i = 1; i < n; ++i) assert(m[i - 1].id < m[i].id); }
    assert(SqFind(SQ_B_HEAVY, spear, 0x4E81) && SqFind(SQ_B_HEAVY, spear, 0x4E81)->last == 42);
    assert(SqHas(SQ_B_GRAB, mermaid) && !SqHas(SQ_B_GRAB, -1) && SqFind(SQ_B_GRAB, spear, 0x4E44) == 0);
    for (int f = 0; f < RX_NFILES; ++f) assert(kSqGRABOff[f] <= kSqGRABOff[f + 1] && kSqRANGEDOff[f] <= kSqRANGEDOff[f + 1] && kSqHEAVYOff[f] <= kSqHEAVYOff[f + 1] && kSqDELAYOff[f] <= kSqDELAYOff[f + 1]);
    // 3. move choice: a shared (human weapon) file forces only moves this enemy used itself
    uint32_t rng = 12345; SqSeen seen; memset(&seen, 0, sizeof seen);
    assert(SqChoose(&T, SQ_B_GRAB, spear, 150, 300, 150, &seen, &rng) == 0);      // not seen yet
    SqSeenAdd(&seen, 0x1730); SqSeenAdd(&seen, 0x1730); assert(seen.n == 1);
    assert(SqChoose(&T, SQ_B_GRAB, spear, 150, 300, 150, &seen, &rng) == 0x1730);
    assert(SqChoose(&T, SQ_B_GRAB, spear, 600, 300, 150, &seen, &rng) == 0);       // nothing learned: grabs only <= 250 cm
    RxLearnAdd(&T, spear, 0x1730, 600); RxLearnAdd(&T, spear, 0x1730, 620);
    assert(SqChoose(&T, SQ_B_GRAB, spear, 640, 300, 150, &seen, &rng) == 0x1730);  // learned start distance wins
    assert(SqChoose(&T, SQ_B_GRAB, spear, 150, 300, 150, &seen, &rng) == 0);       // ... and rules out the close range
    { const SqMove* m; const int n = SqList(SQ_B_GRAB, mermaid, &m); assert(n > 0);   // not shared: no "seen" needed
      const uint32_t id = SqChoose(&T, SQ_B_GRAB, mermaid, 200, 300, 150, 0, &rng); assert(id && SqFind(SQ_B_GRAB, mermaid, id)); }
    assert(SqChoose(&T, SQ_B_RANGED, -1, 900, 300, 150, 0, &rng) == 0);
    for (int i = 0; i < 16; ++i) SqSeenAdd(&seen, 0x5000 + i);                    // ring keeps the last 16
    assert(seen.n == SQ_SEEN && !SqSeenHas(&seen, 0x1730) && SqSeenHas(&seen, 0x500F));
    // 4. learned move for a range
    RxLearnAdd(&T, kat, 0x6300, 450); assert(SqChooseLearned(&T, kat, 500, 150, &rng) == 0x6300 && SqChooseLearned(&T, kat, 900, 150, &rng) == 0);
    // 5. tunnel-vision streak and same-direction dodges
    SqStreak s; memset(&s, 0, sizeof s);
    assert(SqStreakHit(&s, 1, 1000, 2500) == 1 && SqStreakHit(&s, 1, 2000, 2500) == 2 && SqStreakHit(&s, 2, 2100, 2500) == 1);
    assert(SqStreakHit(&s, 2, 2200, 2500) == 2 && SqStreakHit(&s, 2, 6000, 2500) == 1);   // gap over 2.5 s starts again
    SqDodges r; memset(&r, 0, sizeof r);
    assert(!SqRollAdd(&r, 1, 1000, 6000) && !SqRollAdd(&r, 1, 2000, 6000) && SqRollAdd(&r, 1, 3000, 6000));
    assert(!SqRollAdd(&r, 1, 4000, 6000) && !SqRollAdd(&r, 2, 5000, 6000) && !SqRollAdd(&r, 1, 6000, 6000));
    memset(&r, 0, sizeof r); assert(!SqRollAdd(&r, 0, 0, 6000) && !SqRollAdd(&r, 0, 1000, 6000) && !SqRollAdd(&r, 0, 9000, 6000));  // too slow
    // 6. angles
    // 15b heavy feint + ABI
    { int k, ix; assert(SqWhat(2, &k, &ix) && k == 0 && ix == 0 && SqWhat(19, &k, &ix) && ix == 17 && SqWhat(37, &k, &ix) && k == 1 && ix == 17);
      assert(SqWhat(100, &k, &ix) && k == 0 && ix == 18 && SqWhat(120, &k, &ix) && k == 1 && ix == 18 && SqWhat(160, &k, &ix) && k == 3 && ix == 18 && !SqWhat(38, &k, &ix));
      assert(SQ_RN == 29 && kSqRuleNo[SQ_R15] == 15 && !strcmp(kSqKey[SQ_R15], "HeavyFeint")); }
    assert(kSqRuleNo[SQ_R18] == 18 && kSqRuleNo[SQ_R24] == 24 && !strcmp(kSqKey[SQ_R24], "FeintAndGrab"));
    { int k, ix; assert(SqWhat(101, &k, &ix) && ix == 19 && SqWhat(102, &k, &ix) && ix == 20); }
    assert(kSqRuleNo[SQ_R34] == 34 && kSqRuleNo[SQ_R35] == 35 && !strcmp(kSqKey[SQ_R35], "HoldHimDown") && g_sq_ch[0] == 0);
    { int k, ix; assert(SqWhat(103, &k, &ix) && ix == 21 && SqWhat(104, &k, &ix) && ix == 22); }
    assert(kSqRuleNo[SQ_R2] == 2 && kSqRuleNo[SQ_R36] == 36 && !strcmp(kSqKey[SQ_R28], "WoundedRetreat"));
    { int k, ix; assert(SqWhat(109, &k, &ix) && ix == 27 && SqWhat(110, &k, &ix) && ix == 28 && !SqWhat(111, &k, &ix) && SqWhat(165, &k, &ix) && k == 3 && ix == 23); }
    assert(kSqRuleNo[SQ_R27] == 27 && !strcmp(kSqKey[SQ_R27], "OffAngle") && kSqDefChance[SQ_R27] == 25 && kSqDefCd[SQ_R27] == 9000);
    assert(SqInWindup(30, 90) && !SqInWindup(5, 90) && !SqInWindup(85, 90) && !SqInWindup(30, 40));
    { int with = 0; for (int f = 0; f < RX_NFILES; ++f) { const uint32_t id = SqCancelPick(f, 12345u); if (id) ++with; else assert(kCnOff[f + 1] == kCnOff[f]); }
      assert(with == 38 && SqCancelPick(-1, 1) == 0); }
    // observe aggregation
    ObsAdd(3, 77, 200, 800, 300, 0); ObsAdd(3, 77, 400, 1000, 500, 1); ObsAdd(3, 78, 0, 500, 100, 0);
    assert(g_obs_n == 2 && g_obs[0].n == 2 && g_obs[0].nKi == 1 && g_obs[0].sumTravel == 600 && g_obs[0].maxTravel == 400 && g_obs[0].minD == 300 && g_obs[0].maxD == 500 && g_obs[0].maxMs == 1000);
    // 42 flank: player at origin facing +z; enemy behind (-z) is flanking, in front / side is not
    assert(SqIsBehind(0, 0, 0, 1, 0, -300, 100) && SqIsBehind(0, 0, 0, 1, 200, -100, 100));
    assert(!SqIsBehind(0, 0, 0, 1, 0, 300, 100) && !SqIsBehind(0, 0, 0, 1, 300, 0, 100) && !SqIsBehind(0, 0, 0, 1, 300, -30, 100));
    assert(kSqRuleNo[SQ_R42] == 42 && SQ_RN == 29 && !strcmp(kSqKey[SQ_R42], "FlankFair"));
    assert(fabsf(SqAngle(1, 0, 0, 1) - 90.0f) < 0.01f && fabsf(SqAngle(100, 0, -100, 0) - 180.0f) < 0.01f && SqAngle(0, 0, 5, 5) == 0.0f);
    // 7. rolls: switch, chance, cooldown
    g_sq_on[SQ_R9] = 0; g_sq_ch[SQ_R9] = 100; g_sq_cd[SQ_R9] = 5000; assert(!SqRoll(SQ_R9, 1000, &rng));
    g_sq_on[SQ_R9] = 1; assert(SqRoll(SQ_R9, 1000, &rng));
    g_sq_last[SQ_R9] = 1000; assert(!SqRoll(SQ_R9, 3000, &rng) && SqRoll(SQ_R9, 6001, &rng));
    g_sq_ch[SQ_R9] = 0; assert(!SqRoll(SQ_R9, 99999, &rng));
    // 8. HOLD table (group_ai.h): set, refresh, expiry, reuse; off when the squad module is off
    g_ga_hold_on = 1;
    GaHoldSet(0xB0, 2000, 1000); assert(GaHeld(0xB0, 1500) && !GaHeld(0xB0, 2000) && !GaHeld(0xB1, 1500));
    GaHoldSet(0xB0, 1800, 1000); assert(GaHeld(0xB0, 1900));                     // never shortened
    for (int i = 0; i < GA_HOLD_N + 4; ++i) GaHoldSet(0x1000 + i, 5000 + i, 3000);  // full table: the soonest-ending slot is reused
    assert(GaHeld(0x1000 + GA_HOLD_N + 3, 4000));
    g_ga_hold_on = 0; assert(!GaHeld(0x1000 + GA_HOLD_N + 3, 4000));
    { static uint8_t brain[0x1000]; *(float*)(brain + 0x14C) = 77.0f; brain[0x3B5] = 1; g_ga_hold_on = 1;
      GaCancelWant((uint64_t)brain); assert(brain[0x3B5] == 0 && brain[0x50B] == 1 && *(float*)(brain + 0xF9C) == 77.0f); }
    // 9. every rule has a key, a number and sane defaults
    for (int i = 0; i < SQ_RN; ++i) assert(kSqKey[i] && kSqRuleNo[i] > 0 && kSqDefChance[i] >= 0 && kSqDefChance[i] <= 100);
    printf("squad_rules_test: ALL OK (%d rules, grab %d / ranged %d / heavy %d / delay %d moves)\n", SQ_RN, SQ_NGRAB, SQ_NRANGED, SQ_NHEAVY, SQ_NDELAY);
    return 0;
}
