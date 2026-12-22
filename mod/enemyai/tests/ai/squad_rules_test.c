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
static int FakeWritePPS(const char* a, const char* k, const char* v, const char* f) { (void)a; (void)k; (void)v; (void)f; return 1; }
#define WritePrivateProfileStringA FakeWritePPS
static unsigned FakeGPPS(const char* a, const char* k, const char* d, char* out, unsigned n, const char* f) { (void)a; (void)k; (void)f; snprintf(out, n, "%s", d); return 0; }
#define GetPrivateProfileStringA FakeGPPS
static void Log(const char* fmt, ...) { (void)fmt; }
static uintptr_t Grva(uintptr_t rva) { (void)rva; return 0; }
static uint64_t PlayerChar(void) { return 0; }
static uint64_t g_fake_now = 1000;
#define GetTickCount64() g_fake_now
#define RX_PURE_ONLY
// game calls go through GrFn (common/gamerva.h)
#define GrFn(rva) ((uintptr_t)B + Grva(rva))
#include "../../ai/ai_sites.h"   // the offsets the code under test reads (OFF_*), set in main as the game's code would
static int AiHookAt(void** s, uint64_t at, const uint8_t* b, int n, int h, void* d, const char* w) { (void)s; (void)at; (void)b; (void)n; (void)h; (void)d; (void)w; assert(!"no install in this test"); return 0; }
#define AI_HOOK(slot, site, stock, nhead, detour, what) AiHookAt((void**)&(slot), (uint64_t)(site), (stock), (int)sizeof(stock), (nhead), (void*)(detour), (what))
#define AI_NEED(feature, ...) 1
static int AiBossBars(uint64_t* o, int m) { (void)o; (void)m; return 0; }
static void AiPath(char* o, size_t n, const char* f) { snprintf(o, n, "%s", f); }
#include "../../ai/squad_rules.h"

static RxLearnTab T;
static int F(const char* k) { return RxFileByKey((uint32_t)strtoul(k, 0, 16)); }

int main(void) {
    OFF_ENEMYFLAG = 0xAB94; OFF_ROLE = 0x1AE4; OFF_TIMER = 0xFB4; OFF_WANT = 0x3BA; OFF_WANT2 = 0x515;   // game 3.0.1; any values would do
    int dir = 0;
    // 1. motion kinds (FINDINGS 17f, katana player logs): dodges 1080-1083 / 1090-1093 and s020-s023, guard s06x / s08x (s 2-4)
    assert(SqMotionKind(1080, &dir) == SQ_MK_DODGE && dir == 0);
    assert(SqMotionKind(1093, &dir) == SQ_MK_DODGE && dir == 3);
    assert(SqMotionKind(1095, &dir) == SQ_MK_DODGE && dir == 0 && SqMotionKind(1098, &dir) == SQ_MK_DODGE && dir == 3 && SqMotionKind(1094, &dir) == SQ_MK_NONE);   // the ninja style's Evade
    assert(SqMotionKind(2020, &dir) == SQ_MK_DODGE && dir == 0 && SqMotionKind(3022, &dir) == SQ_MK_DODGE && dir == 2);
    assert(SqMotionKind(2061, &dir) == SQ_MK_GUARD && SqMotionKind(2084, &dir) == SQ_MK_GUARD && SqMotionKind(4089, &dir) == SQ_MK_GUARD);
    assert(SqMotionKind(1061, &dir) == SQ_MK_NONE && SqMotionKind(2100, &dir) == SQ_MK_NONE && SqMotionKind(1084, &dir) == SQ_MK_NONE);
    assert(SqMotionKind(30020, &dir) == SQ_MK_NONE && SqMotionKind(0, &dir) == SQ_MK_NONE);   // hit reactions are not dodges
    // 2. generated data: flags and lists (index = reactions file index)
    const int spear = F("EEB022BC"), kat = F("C36664C0"), yasha = F("30B3D498"), dog = F("404C06A6"), mermaid = F("D90DF1E5");
    assert(spear >= 0 && kat >= 0 && yasha >= 0 && dog >= 0 && mermaid >= 0);
    assert((SqFlags(kat) & SQF_SHARED) && (SqFlags(kat) & SQF_HUMAN) && !(SqFlags(kat) & SQF_YOKAI));
    assert((SqFlags(yasha) & SQF_YOKAI) && !(SqFlags(yasha) & SQF_SHARED));
    {   // every weapon the player can hold (the game's weapon table, archive_03 0x4DD2): 8 samurai, 8 ninja, unarmed: human, shared, no archer
        static const uint32_t w[17] = {0xC36664C0, 0x29D407C5, 0x9721535F, 0x55B17131, 0xF8306B0A, 0xB46AEA89, 0x7922CF24, 0x70D20493, 0x5AB52298, 0x3EDA8694, 0x9D2DF011, 0xC6DA99EB, 0xC0FC7705, 0x3684288C, 0xB6BEDC40, 0x238B2A24, 0x9ADCEDE3};
        for (int i = 0; i < 17; ++i) { const int f = SqFlags(RxFileByKey(w[i])); assert((f & SQF_HUMAN) && (f & SQF_SHARED) && !(f & (SQF_YOKAI | SQF_RANGEDROLE))); } }
    assert((SqFlags(dog) & SQF_BEAST) && (SqFlags(mermaid) & SQF_MERMAID) && SqFlags(-1) == 0);
    { const SqMove* m; const int n = SqList(SQ_B_GRAB, spear, &m); assert(n > 0 && SqFind(SQ_B_GRAB, spear, 0x1730));
      for (int i = 1; i < n; ++i) assert(m[i - 1].id < m[i].id); }
    assert(SqFind(SQ_B_HEAVY, spear, 0x4E81) && SqFind(SQ_B_HEAVY, spear, 0x4E81)->last == 42);
    assert(SqHas(SQ_B_GRAB, mermaid) && !SqHas(SQ_B_GRAB, -1) && SqFind(SQ_B_GRAB, spear, 0x4E44) == 0);
    for (int f = 0; f < RX_NFILES; ++f) assert(kSqGRABOff[f] <= kSqGRABOff[f + 1] && kSqRANGEDOff[f] <= kSqRANGEDOff[f + 1] && kSqHEAVYOff[f] <= kSqHEAVYOff[f + 1] && kSqDELAYOff[f] <= kSqDELAYOff[f + 1]);
    // 3. move choice: a shared (human weapon) file forces only moves this enemy used itself
    uint32_t rng = 12345; SqSeen seen; memset(&seen, 0, sizeof seen);
    // since 2026-12-07 a bare throw is never forced: only a throw with a mapped initiator (or a catch-like entry) is a candidate, and the initiator is what gets forced
    uint32_t gid = 0, gexp = 0;
    { const SqMove* m; const int n = SqList(SQ_B_GRAB, spear, &m);
      for (int i = 0; i < n && !gid; ++i) if (GiInitOf(spear, m[i].id) || (m[i].first == 0 && m[i].last == 0)) { gid = m[i].id; gexp = GiInitOf(spear, gid) ? GiInitOf(spear, gid) : gid; } }
    assert(gid && gexp);
    assert(SqChoose(&T, SQ_B_GRAB, spear, 150, 300, 150, &seen, &rng) == 0);      // not seen yet
    SqSeenAdd(&seen, gid); SqSeenAdd(&seen, gid); assert(seen.n == 1);
    { const uint32_t c = SqChoose(&T, SQ_B_GRAB, spear, 150, 300, 150, &seen, &rng); assert(c == gexp); }
    assert(SqChoose(&T, SQ_B_GRAB, spear, 600, 300, 150, &seen, &rng) == 0);       // nothing learned: grabs only <= 250 cm
    RxLearnAdd(&T, spear, gid, 600); RxLearnAdd(&T, spear, gid, 620);
    assert(SqChoose(&T, SQ_B_GRAB, spear, 640, 300, 150, &seen, &rng) == gexp);    // learned start distance wins
    assert(SqChoose(&T, SQ_B_GRAB, spear, 150, 300, 150, &seen, &rng) == 0);       // ... and rules out the close range
    { const SqMove* m; const int n = SqList(SQ_B_GRAB, mermaid, &m); assert(n > 0);   // not shared: no "seen" needed
      const uint32_t id = SqChoose(&T, SQ_B_GRAB, mermaid, 200, 300, 150, 0, &rng); (void)id; }   // since 2026-12-07 a mermaid bare throw is not forced either, so id may be 0 (no mapped initiator in range)
    assert(SqChoose(&T, SQ_B_RANGED, -1, 900, 300, 150, 0, &rng) == 0);
    for (int i = 0; i < 16; ++i) SqSeenAdd(&seen, 0x5000 + i);                    // ring keeps the last 16
    assert(seen.n == SQ_SEEN && !SqSeenHas(&seen, 0x1730) && SqSeenHas(&seen, 0x500F));
    // 4. learned move for a range
    RxLearnAdd(&T, kat, 0x6300, 450); assert(SqChooseLearned(&T, kat, 500, 150, &rng) == 0x6300 && SqChooseLearned(&T, kat, 900, 150, &rng) == 0);
    // 5. same-direction dodges (the TunnelVision streak was deleted 2026-12-08)
    SqDodges r; memset(&r, 0, sizeof r);
    assert(!SqRollAdd(&r, 1, 1000, 6000) && !SqRollAdd(&r, 1, 2000, 6000) && SqRollAdd(&r, 1, 3000, 6000));
    assert(!SqRollAdd(&r, 1, 4000, 6000) && !SqRollAdd(&r, 2, 5000, 6000) && !SqRollAdd(&r, 1, 6000, 6000));
    memset(&r, 0, sizeof r); assert(!SqRollAdd(&r, 0, 0, 6000) && !SqRollAdd(&r, 0, 1000, 6000) && !SqRollAdd(&r, 0, 9000, 6000));  // too slow
    // 6. angles
    // menu ABI after the 2026-12-08 deletion: 16 rules, switches 2+i, chances 20+i, cooldowns 40+i, fired counts 60+i
    { int k, ix; assert(SQ_RN == 16);
      assert(SqWhat(2, &k, &ix) && k == 0 && ix == 0 && SqWhat(17, &k, &ix) && k == 0 && ix == 15 && !SqWhat(18, &k, &ix));
      assert(SqWhat(20, &k, &ix) && k == 1 && ix == 0 && SqWhat(35, &k, &ix) && k == 1 && ix == 15 && !SqWhat(36, &k, &ix));
      assert(SqWhat(40, &k, &ix) && k == 2 && ix == 0 && SqWhat(55, &k, &ix) && k == 2 && ix == 15 && !SqWhat(56, &k, &ix));
      assert(SqWhat(60, &k, &ix) && k == 3 && ix == 0 && SqWhat(75, &k, &ix) && k == 3 && ix == 15 && !SqWhat(76, &k, &ix) && !SqWhat(100, &k, &ix)); }
    { static const int no[16] = {9, 12, 13, 17, 20, 22, 33, 49, 18, 24, 2, 16, 23, 28, 36, 27};
      static const char* const key[16] = {"WhiffPunish", "LandingPunish", "ReadTheRoll", "AntiTurtle", "BlockAndGrab", "ProtectArcher", "UseTheBeast", "HealGrab",
          "PokeToHeavy", "FeintAndGrab", "DontEatCharge", "BreakTheLoop", "TagOut", "WoundedRetreat", "MageBehindWall", "OffAngle"};
      for (int i = 0; i < 16; ++i) assert(kSqRuleNo[i] == no[i] && !strcmp(kSqKey[i], key[i])); }
    assert(kSqRuleNo[SQ_R27] == 27 && !strcmp(kSqKey[SQ_R27], "OffAngle") && kSqDefChance[SQ_R27] == 25 && kSqDefCd[SQ_R27] == 9000);
    assert(SqInWindup(30, 90) && !SqInWindup(5, 90) && !SqInWindup(85, 90) && !SqInWindup(30, 40));
    { int with = 0; for (int f = 0; f < RX_NFILES; ++f) { const uint32_t id = SqCancelPick(f, 12345u); if (id) ++with; else assert(kCnOff[f + 1] == kCnOff[f]); }
      assert(with == 39 && SqCancelPick(-1, 1) == 0); }
    // observe aggregation
    // 42 flank: player at origin facing +z; enemy behind (-z) is flanking, in front / side is not
    assert(SqIsBehind(0, 0, 0, 1, 0, -300, 100) && SqIsBehind(0, 0, 0, 1, 200, -100, 100));
    assert(!SqIsBehind(0, 0, 0, 1, 0, 300, 100) && !SqIsBehind(0, 0, 0, 1, 300, 0, 100) && !SqIsBehind(0, 0, 0, 1, 300, -30, 100));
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
    { static uint8_t brain[0x1000]; *(float*)(brain + 0x14C) = 77.0f; brain[OFF_WANT] = 1; g_ga_hold_on = 1;
      GaCancelWant((uint64_t)brain); assert(brain[OFF_WANT] == 0 && brain[OFF_WANT2] == 1 && *(float*)(brain + OFF_TIMER) == 77.0f); }
    // 9. every rule has a key, a number and sane defaults
    for (int i = 0; i < SQ_RN; ++i) assert(kSqKey[i] && kSqRuleNo[i] > 0 && kSqDefChance[i] >= 0 && kSqDefChance[i] <= 100);
    printf("squad_rules_test: ALL OK (%d rules, grab %d / ranged %d / heavy %d / delay %d moves)\n", SQ_RN, SQ_NGRAB, SQ_NRANGED, SQ_NHEAVY, SQ_NDELAY);
    return 0;
}
