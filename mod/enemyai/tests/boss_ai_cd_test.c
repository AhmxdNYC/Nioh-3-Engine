// human #152657 / TASK #152665: [BossAI] AttackCooldownPct aggression knob (enemyai/boss_ai_cd.h). No game access:
// (1) AcdScaleSet on a synthetic act-set table, same selection rule as 9BACFC (group < 0 -> idx only, else every entry of the group);
// (2) the rebuilt 9BACFC trampoline executes (both js paths) on a fake site with the real 13 v2.02 prologue bytes;
// (3) AcdInstall patches the fake site, the detour calls the original and then scales the recast timers of the controller.
// (4) TASK #152716 AttackCooldownScope: parse; scope boss scales only a published boss brain (log names the boss), scope all scales every AI.
// (5) TASK #152797 attack timer 2757A8: dt scale, expiry clock, trampoline on a fake site with the real 15 prologue bytes and a body that
//     mimics the native countdown (F9C <= 0 -> reload C+0x14C, else F9C -= (int)dt); boss scope runs it pct-faster, others stock.
// (6) removed: TASK #153005 behaviour clock hook dropped by TASK #153322 (lever 3 flat, froze Yoritomo once).
// (7)/(8) moved with the decide-frame hook to tools/combat/tests/decide_test.c. Was: (7) TASK #153400 decide frame row+0xEA: EaScale; the three 7-byte loads (real v2.02 bytes) patched to the near stubs return EA*pct/100
//     for a published boss actor (state+0xE0), stock otherwise, keep the live rcx; a mismatching load fails closed.
// (8) TASK #153902 EA -1 fallback: EaRowMark / EaAttackRow / EaFallbackFrame on synthetic records; the two bit-19 tests (real v2.02 bytes
//     480105 rdi / 4801C2 rsi, the latter followed by the real 4801CC load as in the game) report bit 19 only for a boss attack row whose
//     own transition list (fake action object +0x50/+0x58/+0x5A) has an end frame; the load then returns that frame scaled; EA rows unchanged.
//     TASK #160312: with no record end, the own last timed damaging hitbox end (+0x40/+0x48/+0x4A), unscaled; record end still wins.
// (9) TASK #153194 AI timers algo+0x1098[12]: TmrScaleVal (pct 50/100/200), and the real v2.02 SetTimer / SetTimerRandom leaf + setter
//     bytes on a fake image: hooked leaves write v*pct/100 (lo..hi scaled) for a boss, stock for a non-boss (even with scope all),
//     pct 100 = stock, -1 unchanged, leaf mismatch = not hooked.
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#undef NDEBUG
#include <assert.h>
static uintptr_t B;
static uintptr_t Grva(uintptr_t rva) { return rva; }
static char g_last[512]; static int g_nlog;
static void Log(const char* f, ...) { va_list a; va_start(a, f); vsnprintf(g_last, sizeof g_last, f, a); va_end(a); ++g_nlog; printf("  log: %s\n", g_last); }
#include "../boss_ai_cd.h"

static uint8_t ent[6 * ACD_ENTRY_SIZE];
static void SetEnt(int i, int16_t recast60, int16_t group) { memcpy(ent + i * ACD_ENTRY_SIZE + 0x1A, &recast60, 2); memcpy(ent + i * ACD_ENTRY_SIZE + 0x24, &group, 2); }
static int Near(float a, float b) { return fabsf(a - b) < 1e-4f; }

int main(void) {
    assert(AcdScopeParse("boss") == ACD_SCOPE_BOSS && AcdScopeParse("all") == ACD_SCOPE_ALL && AcdScopeParse(" ALL \r\n") == ACD_SCOPE_ALL);
    assert(AcdScopeParse("") == ACD_SCOPE_BOSS && AcdScopeParse(0) == ACD_SCOPE_BOSS && AcdScopeParse("allx") == ACD_SCOPE_BOSS && AcdScopeParse("al") == ACD_SCOPE_BOSS);
    assert(AcdWants(ACD_SCOPE_ALL, 0) && AcdWants(ACD_SCOPE_ALL, 1) && AcdWants(ACD_SCOPE_BOSS, 1) && !AcdWants(ACD_SCOPE_BOSS, 0));
    printf("scope parse: ok\n");
    assert(AcdClampPct(5) == 10 && AcdClampPct(1000) == 400 && AcdClampPct(50) == 50 && AcdClampPct(100) == 100);
    // entries: 0,1,3 group 2; 2 group -1; 4 group 0; 5 group 2 but recast 0 (native leaves 0)
    SetEnt(0, 300, 2); SetEnt(1, 120, 2); SetEnt(2, 600, -1); SetEnt(3, 60, 2); SetEnt(4, 90, 0); SetEnt(5, 0, 2);
    float r[6] = {5, 2, 7.5f, 1, 1.5f, 0};  // as FC3860 wrote them (idx 0 started; stale others)
    int g; float x, y;
    int n = AcdScaleSet(r, ent, 6, 0, 50, &g, &x, &y);
    assert(n == 3 && g == 2 && Near(x, 5) && Near(y, 2.5f));
    assert(Near(r[0], 2.5f) && Near(r[1], 1) && Near(r[3], 0.5f) && Near(r[2], 7.5f) && Near(r[4], 1.5f) && r[5] == 0);
    // negative group: only idx
    float r2[6] = {1, 1, 10, 1, 1, 0};
    n = AcdScaleSet(r2, ent, 6, 2, 200, &g, &x, &y);
    assert(n == 1 && g == -1 && Near(r2[2], 20) && Near(r2[0], 1) && Near(r2[1], 1));
    // pct 100 = untouched; out of range idx = untouched
    float r3[6] = {5, 2, 7.5f, 1, 1.5f, 0};
    assert(AcdScaleSet(r3, ent, 6, 0, 100, &g, &x, &y) == 0 && Near(r3[0], 5));
    assert(AcdScaleSet(r3, ent, 6, 6, 50, &g, &x, &y) == 0 && AcdScaleSet(r3, ent, 6, -1, 50, &g, &x, &y) == 0 && Near(r3[0], 5));
    // group 0 is a real group (jns in 9BACFC): entry 4 alone here
    n = AcdScaleSet(r3, ent, 6, 4, 10, &g, &x, &y);
    assert(n == 1 && g == 0 && Near(r3[4], 0.15f));
    printf("scale: ok\n");

    // fake site: real prologue, site+13: mov eax,1; add rsp,20; pop rbx; ret   site+0x83: mov eax,2; ret
    uint8_t* site = (uint8_t*)VirtualAlloc(0, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    memset(site, 0xCC, 0x1000);
    memcpy(site, kAcdPrologue, 13);
    const uint8_t body[] = {0xB8, 1, 0, 0, 0, 0x48, 0x83, 0xC4, 0x20, 0x5B, 0xC3};
    memcpy(site + 13, body, sizeof body);
    const uint8_t neg[] = {0xB8, 2, 0, 0, 0, 0xC3};
    memcpy(site + 0x83, neg, sizeof neg);
    uint8_t* tr = (uint8_t*)VirtualAlloc(0, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    memset(tr, 0xCC, 64);
    AcdTrampoline(tr, (uint64_t)site);
    int (*t)(uint64_t, int) = (int (*)(uint64_t, int))tr;
    assert(t(0, 3) == 1 && t(0, 0) == 1 && t(0, -1) == 2);
    printf("trampoline: ok\n");

    // install on the fake site: native body only returns; the detour must then scale controller C's timers
    site[0x83] = 0xC3;  // the native byte at 9BAD7F
    B = (uintptr_t)site - 0x9BACFC;
    static uint8_t C[0x2000]; float rc[6] = {5, 2, 7.5f, 1, 1.5f, 0};
    *(float**)(C + 0x14F0) = rc; *(uint8_t**)(C + 0x1FE0) = ent; C[0x1FF8] = 6;
    g_nlog = 0;
    assert(AcdInstall(100, ACD_SCOPE_BOSS) == 0 && g_acd_state == 0 && memcmp(site, kAcdPrologue, 13) == 0);  // 100: not installed
    assert(AcdInstall(25, ACD_SCOPE_BOSS) == 1 && g_acd_state == 1 && strstr(g_last, "AGGRO: installed pct=25 scope=bosses only"));
    assert(site[0] == 0x48 && site[1] == 0xB8 && site[12] == 0x90);
    // scope boss, no boss published: C is a normal enemy -> stock recast, no log
    g_nlog = 0;
    ((void (*)(uint64_t, int))site)((uint64_t)C, 1);
    assert(Near(rc[0], 5) && Near(rc[1], 2) && Near(rc[3], 1) && g_nlog == 0);
    // another controller published as the boss: C still untouched
    AcdBoss bl[2]; memset(bl, 0, sizeof bl);
    static uint8_t C2[0x2000];
    bl[0].ai = (uint64_t)C2; bl[0].actor = 0x1234; bl[0].chr = 16102; snprintf(bl[0].name, sizeof bl[0].name, "Yoritomo");
    AcdPublish(bl, 1);
    ((void (*)(uint64_t, int))site)((uint64_t)C, 1);
    assert(Near(rc[1], 2) && g_nlog == 0);
    // C published as a boss: scaled, log names it
    bl[1].ai = (uint64_t)C; bl[1].actor = 0x5678; bl[1].chr = 15000; snprintf(bl[1].name, sizeof bl[1].name, "Yasha");
    AcdPublish(bl, 2);
    ((void (*)(uint64_t, int))site)((uint64_t)C, 1);
    assert(Near(rc[0], 1.25f) && Near(rc[1], 0.5f) && Near(rc[3], 0.25f) && Near(rc[2], 7.5f) && rc[5] == 0);
    assert(strstr(g_last, "AGGRO: Yasha (chr 15000) set idx=1 group=2 recast 2.00->0.50 s (entries=3)") && strstr(g_last, "actor=0000000000005678"));
    ((void (*)(uint64_t, int))site)((uint64_t)C, -1);  // negative idx goes down the js path, nothing scaled
    assert(Near(rc[0], 1.25f));
    printf("scope boss: ok\n");
    // boss gone (empty list): back to stock for C
    AcdPublish(0, 0); rc[2] = 10;
    ((void (*)(uint64_t, int))site)((uint64_t)C, 2);
    assert(Near(rc[2], 10));
    // scope all (live reload): C scaled with no boss published, log says 'not a boss'
    assert(AcdInstall(50, ACD_SCOPE_ALL) == 1 && strstr(g_last, "scope=all AI characters"));
    ((void (*)(uint64_t, int))site)((uint64_t)C, 2);
    assert(Near(rc[2], 5) && strstr(g_last, "AGGRO: not a boss set idx=2 group=-1 recast 10.00->5.00 s (entries=1)"));
    printf("scope all: ok\n");
    // live reload to 100: hook stays, no-op
    AcdInstall(100, ACD_SCOPE_ALL); rc[2] = 10;
    ((void (*)(uint64_t, int))site)((uint64_t)C, 2);
    assert(Near(rc[2], 10));
    // mismatch fails closed
    g_acd_state = 0; uint8_t* s2 = (uint8_t*)VirtualAlloc(0, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    memset(s2, 0xCC, 0x1000); B = (uintptr_t)s2 - 0x9BACFC;
    assert(AcdInstall(50, ACD_SCOPE_BOSS) == 0 && g_acd_state == -1 && strstr(g_last, "mismatch") && s2[0] == 0xCC);
    printf("install: ok\n");

    // (5) attack timer
    assert(Near(AtkScaleDt(1.0f, 100), 1.0f) && Near(AtkScaleDt(1.0f, 50), 2.0f) && Near(AtkScaleDt(16.0f, 400), 4.0f) && Near(AtkScaleDt(3.0f, 30), 10.0f));
    { AtkClock k[2]; memset(k, 0, sizeof k);
      assert(AtkClockLap(k, 2, 0xA, 1000) == 0 && AtkClockLap(k, 2, 0xA, 4500) == 3500 && AtkClockLap(k, 2, 0xB, 5000) == 0);
      assert(AtkClockLap(k, 2, 0xC, 6000) == 0 && k[0].c == 0xC && k[1].c == 0xB);  // full: oldest (A, last 4500) reused
      assert(AtkClockLap(k, 2, 0xB, 7000) == 2000); }
    printf("attack timer pure: ok\n");
    uint8_t* as = (uint8_t*)VirtualAlloc(0, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    memset(as, 0xCC, 0x1000);
    memcpy(as, kAtkPrologue, 15);
    const uint8_t abody[] = {
        0x8B, 0x81, 0x9C, 0x0F, 0x00, 0x00,        // mov eax,[rcx+F9C]
        0x85, 0xC0, 0x7F, 0x0E,                    // test eax,eax; jg dec
        0x8B, 0x81, 0x4C, 0x01, 0x00, 0x00,        // mov eax,[rcx+14C]
        0x89, 0x81, 0x9C, 0x0F, 0x00, 0x00,        // mov [rcx+F9C],eax
        0xEB, 0x0C,                                // jmp done
        0xF3, 0x0F, 0x2C, 0xD1, 0x29, 0xD0,        // dec: cvttss2si edx,xmm1; sub eax,edx
        0x89, 0x81, 0x9C, 0x0F, 0x00, 0x00,        // mov [rcx+F9C],eax
        0x48, 0x83, 0xC4, 0x20, 0x5F,              // done: add rsp,20; pop rdi
        0x48, 0x8B, 0x5C, 0x24, 0x08, 0x48, 0x8B, 0x74, 0x24, 0x10, 0xC3};  // mov rbx,[rsp+8]; mov rsi,[rsp+10]; ret
    memcpy(as + 15, abody, sizeof abody);
    static uint8_t A[0x2000], A2[0x2000];
    *(int*)(A + 0xF9C) = 100; *(int*)(A + 0x14C) = 300; *(int*)(A2 + 0xF9C) = 100; *(int*)(A2 + 0x14C) = 300;
    uint8_t* atr = (uint8_t*)VirtualAlloc(0, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    AtkTrampoline(atr, (uint64_t)as);
    ((void (*)(uint64_t, float))atr)((uint64_t)A, 4.0f);
    assert(*(int*)(A + 0xF9C) == 96);
    printf("attack trampoline: ok\n");
    B = (uintptr_t)as - 0x2757A8;
    assert(AtkInstall(100) == 0 && g_atk_state == 0 && memcmp(as, kAtkPrologue, 15) == 0);
    InterlockedExchange(&g_acd_pct, 25); InterlockedExchange(&g_acd_scope, ACD_SCOPE_BOSS);
    g_ai_off.role = 0x1AA4; g_ai_off.timer = 0xF9C; g_ai_off.want = 0x3B5;  // read from the real function in countdown_dump_test.c; this site is only its first bytes
    assert(AtkInstall(25) == 1 && g_atk_state == 1 && strstr(g_last, "ATKT: installed") && strstr(g_last, "x4.00 for bosses only"));
    assert(as[0] == 0x48 && as[1] == 0xB8 && as[14] == 0x90);
    void (*tick)(uint64_t, float) = (void (*)(uint64_t, float))as;
    AcdBoss ab; memset(&ab, 0, sizeof ab); ab.ai = (uint64_t)A; ab.actor = 0x77; ab.chr = 15101; snprintf(ab.name, sizeof ab.name, "Yamagata");
    AcdPublish(&ab, 1);
    g_nlog = 0;
    tick((uint64_t)A2, 4.0f); tick((uint64_t)A, 4.0f);  // A2 not a boss: stock step 4; A boss: 4 * 100/25 = 16
    assert(*(int*)(A2 + 0xF9C) == 96 && *(int*)(A + 0xF9C) == 80 && g_nlog == 0);
    *(int*)(A + 0xF9C) = 0;
    tick((uint64_t)A, 4.0f);  // expiry: native reload to C+0x14C, logged with the boss name
    assert(*(int*)(A + 0xF9C) == 300 && strstr(g_last, "ATKT: Yamagata (chr 15101) attack timer expired (may attack), 0 ms since last expiry, reload 300"));
    InterlockedExchange(&g_acd_pct, 100);  // live reload to 100: stock for everyone
    tick((uint64_t)A, 4.0f);
    assert(*(int*)(A + 0xF9C) == 296);
    InterlockedExchange(&g_acd_pct, 50); InterlockedExchange(&g_acd_scope, ACD_SCOPE_ALL);
    tick((uint64_t)A2, 4.0f);
    assert(*(int*)(A2 + 0xF9C) == 88);
    printf("attack timer hook: ok\n");
    // mismatch fails closed
    g_atk_state = 0; memset(as, 0xCC, 32);
    assert(AtkInstall(50) == 0 && g_atk_state == -1 && strstr(g_last, "2757A8 prologue mismatch"));
    {   // (9) AI timers (TASK #153194)
        assert(TmrScaleVal(300, 100) == 300 && TmrScaleVal(300, 50) == 150 && TmrScaleVal(300, 200) == 600);
        assert(TmrScaleVal(1, 50) == 1 && TmrScaleVal(3, 50) == 2 && TmrScaleVal(0, 50) == 0 && TmrScaleVal(-1, 200) == -1 && TmrScaleVal(5000, 30) == 1500);
        assert(TmrScaleVal(0x7FFFFFFF, 400) == 0x7FFFFFFF && TmrScaleVal(480, 10) == 48);
        printf("timer pure: ok\n");
        // fake image: the real leaf + setter-head bytes; setter tails completed by hand
        //   8DCA40 tail: ret right after the timer store (the 0x1420 online copy is not modelled)
        //   35F17C tail: rand term taken as 0 -> timer = lo: mov eax,edi; mov [rbx+rsi*4+0x1098],eax; mov rbx,[rsp+30]; mov rsi,[rsp+38]; add rsp,20; pop rdi; ret
        // one fake image spanning both real RVAs: B = img - 0x35F000, so B+35F158 and B+8DCA20 are both inside it
        const size_t span = 0x8DD000 - 0x35F000;
        uint8_t* img = (uint8_t*)VirtualAlloc(0, span, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
        memset(img, 0xCC, span);
        uint8_t* lr = img + 0x158; uint8_t* ls = img + (0x8DCA20 - 0x35F000);
        memcpy(ls, kTmrSet, sizeof kTmrSet); ls[sizeof kTmrSet] = 0xC3;
        const uint8_t rtail[] = {0x89, 0xF8, 0x89, 0x84, 0xB3, 0x98, 0x10, 0x00, 0x00, 0x48, 0x8B, 0x5C, 0x24, 0x30, 0x48, 0x8B, 0x74, 0x24, 0x38,
                                 0x48, 0x83, 0xC4, 0x20, 0x5F, 0xC3};
        memcpy(lr, kTmrRnd, sizeof kTmrRnd); memcpy(lr + sizeof kTmrRnd, rtail, sizeof rtail);
        uint8_t (*leafS)(uint64_t, uint64_t, uint64_t) = (uint8_t (*)(uint64_t, uint64_t, uint64_t))ls;
        uint8_t (*leafR)(uint64_t, uint64_t, uint64_t) = (uint8_t (*)(uint64_t, uint64_t, uint64_t))lr;
        static uint8_t AB[0x2000], AN[0x2000];  // boss brain, non-boss brain
        int nodeS[8] = {0}, nodeR[9] = {0};
        nodeS[6] = 3; nodeS[7] = 300;                  // SetTimer(3, 300): +0x18 idx, +0x1C v
        nodeR[6] = 5; nodeR[7] = 200; nodeR[8] = 240;  // SetTimerRandom(5, 200..240): +0x20 hi
        int* tb = (int*)(AB + TMR_OFF_TIMERS); int* tn = (int*)(AN + TMR_OFF_TIMERS);
        assert(leafS((uint64_t)nodeS, 0, (uint64_t)AB) == 1 && tb[3] == 300);  // native leaves, not hooked yet
        assert(leafR((uint64_t)nodeR, 0, (uint64_t)AB) == 1 && tb[5] == 200);
        printf("timer native leaves: ok\n");
        B = (uintptr_t)img - 0x35F000;
        g_tmr_state = 0; InterlockedExchange(&g_acd_pct, 100);
        assert(TmrInstall(100) == 0 && g_tmr_state == 0 && memcmp(ls, kTmrSet, sizeof kTmrSet) == 0);  // 100: not installed
        // SetTimerRandom leaf corrupted first: mismatch fails closed for that leaf only
        lr[0] ^= 0xFF;
        InterlockedExchange(&g_acd_pct, 50); InterlockedExchange(&g_acd_scope, ACD_SCOPE_ALL);  // scope 'all' must not reach non-bosses here
        assert(TmrInstall(50) == 1 && strstr(g_last, "SetTimer hooked, SetTimerRandom stock") && strstr(g_last, "x0.50 for bosses only"));
        assert(ls[0] == 0x48 && ls[1] == 0xB8 && ls[10] == 0xFF && ls[11] == 0xE0);
        AcdBoss tbo; memset(&tbo, 0, sizeof tbo); tbo.ai = (uint64_t)AB; tbo.actor = 0x55; tbo.chr = 16102; snprintf(tbo.name, sizeof tbo.name, "Yoritomo");
        AcdPublish(&tbo, 1);
        static const int pcts[3] = {50, 100, 200}, want[3] = {150, 300, 600};
        for (int i = 0; i < 3; ++i) {
            InterlockedExchange(&g_acd_pct, pcts[i]); tb[3] = tn[3] = 0; g_nlog = 0;
            assert(leafS((uint64_t)nodeS, 0, (uint64_t)AB) == 1 && tb[3] == want[i]);
            assert(leafS((uint64_t)nodeS, 0, (uint64_t)AN) == 1 && tn[3] == 300);  // non-boss: stock
            if (pcts[i] != 100) assert(g_nlog == 1 && strstr(g_last, "AITMR: Yoritomo (chr 16102) SetTimer timer[3] 300 -> "));
            else assert(g_nlog == 0);
        }
        nodeS[7] = -1; InterlockedExchange(&g_acd_pct, 50); assert(leafS((uint64_t)nodeS, 0, (uint64_t)AB) == 1 && tb[3] == -1);  // -1 (off) unchanged
        nodeS[7] = 300;
        printf("timer SetTimer hook: ok\n");
        // SetTimerRandom leaf restored, fresh install hooks it (SetTimer already patched -> mismatch -> reported stock)
        lr[0] ^= 0xFF; g_tmr_state = 0;
        assert(TmrInstall(200) == 1 && strstr(g_last, "SetTimer stock, SetTimerRandom hooked") && lr[0] == 0x48 && lr[1] == 0xB8);
        static const int wantR[3] = {100, 200, 400};  // lo scaled (fake setter: rand term 0)
        for (int i = 0; i < 3; ++i) {
            InterlockedExchange(&g_acd_pct, pcts[i]); tb[5] = tn[5] = 0;
            assert(leafR((uint64_t)nodeR, 0, (uint64_t)AB) == 1 && tb[5] == wantR[i]);
            assert(leafR((uint64_t)nodeR, 0, (uint64_t)AN) == 1 && tn[5] == 200);
            if (pcts[i] == 50) assert(strstr(g_last, "SetTimerRandom timer[5] 200..240 -> 100..120"));
            if (pcts[i] == 200) assert(strstr(g_last, "SetTimerRandom timer[5] 200..240 -> 400..480"));
        }
        AcdPublish(0, 0); InterlockedExchange(&g_acd_scope, ACD_SCOPE_BOSS);
        printf("timer SetTimerRandom hook: ok\n");
    }
    printf("boss_ai_cd_test: PASS\n");

    return 0;
}
