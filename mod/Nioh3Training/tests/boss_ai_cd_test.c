// human #152657 / TASK #152665: [BossAI] AttackCooldownPct aggression knob (src/boss_ai/boss_ai_cd.h). No game access:
// (1) AcdScaleSet on a synthetic act-set table, same selection rule as 9BACFC (group < 0 -> idx only, else every entry of the group);
// (2) the rebuilt 9BACFC trampoline executes (both js paths) on a fake site with the real 13 v2.02 prologue bytes;
// (3) AcdInstall patches the fake site, the detour calls the original and then scales the recast timers of the controller.
// (4) TASK #152716 AttackCooldownScope: parse; scope boss scales only a published boss brain (log names the boss), scope all scales every AI.
// (5) TASK #152797 attack timer 2757A8: dt scale, expiry clock, trampoline on a fake site with the real 15 prologue bytes and a body that
//     mimics the native countdown (F9C <= 0 -> reload C+0x14C, else F9C -= (int)dt); boss scope runs it pct-faster, others stock.
// (6) removed: TASK #153005 behaviour clock hook dropped by TASK #153322 (lever 3 flat, froze Yoritomo once).
// (7) TASK #153400 decide frame row+0xEA: EaScale; the three 7-byte loads (real v2.02 bytes) patched to the near stubs return EA*pct/100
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
#include "../../training/boss_ai/boss_ai_cd.h"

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
    {   // (7) TASK #153400 lever 4: decide frame row+0xEA. EaScale, then the three stubs run from fake sites that do the native load.
        assert(EaScale(200, 100) == 200 && EaScale(200, 50) == 100 && EaScale(158, 30) == 47 && EaScale(1, 10) == 1);
        assert(EaScale(0, 50) == 0 && EaScale(-5, 50) == -5 && EaScale(20000, 400) == 0x7FFF);
        // Fake image: v2.02 RVAs 48008D / 4800D4 / 4801CC each sit inside a small function that does the native load.
        // site k: push rbx; push rdi; push rsi; mov rbx,rcx; mov rdi,rdx; mov rsi,rdx; mov ecx,77 (live rcx); <7-byte load>;
        // (k 1: mov eax,edx); add eax,ecx (rcx must survive the stub); pop rsi; pop rdi; pop rbx; ret. 3 pushes + ret = aligned call site.
        typedef int (*SiteFn)(uint64_t, uint64_t);
        uint8_t* img = (uint8_t*)VirtualAlloc(0, 0x490000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE); assert(img);
        const uintptr_t rv[3] = {0x48008D, 0x4800D4, 0x4801CC};
        uint8_t* fn[3];
        static const uint8_t pre[] = {0x53, 0x57, 0x56, 0x48, 0x89, 0xCB, 0x48, 0x89, 0xD7, 0x48, 0x89, 0xD6, 0xB9, 77, 0, 0, 0};
        static const uint8_t post[] = {0x01, 0xC8, 0x5E, 0x5F, 0x5B, 0xC3};
        for (int k = 0; k < 3; ++k) {
            // k 2 (sub action): as in the game, 4801C2 'mov eax,[rsi+0x18]; bt rax,0x13; jae +N' sits right before the 4801CC load;
            // jae (bit 19 clear) returns -1 = 'never'.
            const uintptr_t at = k == 2 ? 0x4801C2 : rv[k];
            uint8_t* p = fn[k] = img + at - sizeof pre;
            memcpy(p, pre, sizeof pre); p += sizeof pre;
            assert(p == img + at);
            uint8_t* jae = 0;
            if (k == 2) { memcpy(p, kEaBit[1], 8); p += 8; *p++ = 0x73; jae = p++; assert(p == img + rv[2]); }
            memcpy(p, kEaLoad[k], 7); p += 7;
            if (k == 1) { *p++ = 0x89; *p++ = 0xD0; }  // mov eax, edx
            memcpy(p, post, sizeof post); p += sizeof post;
            if (jae) { *jae = (uint8_t)(p - (jae + 1)); *p++ = 0xB8; memset(p, 0xFF, 4); p += 4; memcpy(p, post + 2, 4); }  // mov eax,-1; pops; ret
        }
        // main-row bit-19 test 480105: returns (CF ? 1000 : 0) + ecx (the live rcx must survive the stub)
        uint8_t* fbit = img + 0x480105 - sizeof pre;
        {
            uint8_t* p = fbit; memcpy(p, pre, sizeof pre); p += sizeof pre; assert(p == img + 0x480105);
            memcpy(p, kEaBit[0], 8); p += 8;
            static const uint8_t t[] = {0x0F, 0x92, 0xC0, 0x0F, 0xB6, 0xC0, 0x69, 0xC0, 0xE8, 0x03, 0x00, 0x00};  // setc al; movzx eax,al; imul eax,1000
            memcpy(p, t, sizeof t); p += sizeof t; memcpy(p, post, sizeof post);
        }
        static uint8_t row[0x150], state[0x400], actor[16], other[16];
        int16_t ea = 200; memcpy(row + 0xEA, &ea, 2);
        uint32_t f18 = EA_BIT19; memcpy(row + 0x18, &f18, 4);  // an EA row: bit 19 set (all 80 Yoritomo EA rows have it)
        uint64_t ap = (uint64_t)actor; memcpy(state + 0xE0, &ap, 8);
        for (int k = 0; k < 3; ++k) assert(((SiteFn)fn[k])((uint64_t)state, (uint64_t)row) == 277);  // native: 200 + 77
        assert(((SiteFn)fbit)((uint64_t)state, (uint64_t)row) == 1077);                   // native bit-19 test: CF set + live ecx
        B = (uintptr_t)img;
        AcdBoss eb; memset(&eb, 0, sizeof eb); eb.ai = 0x1111; eb.actor = (uint64_t)actor; eb.chr = 0xB35; strcpy(eb.name, "Yoritomo");
        AcdPublish(&eb, 1); InterlockedExchange(&g_acd_scope, ACD_SCOPE_BOSS);
        assert(EaInstall(100) == 0 && g_ea_state == 0);                       // 100 = not installed
        assert(EaSetLive(70) == 0 && g_ea_pct == 100);                       // Boss Rush: no live pct before the hook is in (never patched mid-fight)
        assert(EaInstall(50) == 1 && g_ea_state == 1 && img[0x48008D] == 0xE8 && img[0x48008D + 5] == 0x90 && img[0x4801CC] == 0xE8);
        for (int k = 0; k < 3; ++k) {
            const int r = ((SiteFn)fn[k])((uint64_t)state, (uint64_t)row);
            printf("  ea site %d -> %d\n", k, r); assert(r == 100 + 77);           // boss: 200 * 50%, live ecx 77 kept
        }
        assert(strstr(g_last, "AGGREA: Yoritomo (chr 2869)") && strstr(g_last, "decide frame 200 -> 100"));
        ap = (uint64_t)other; memcpy(state + 0xE0, &ap, 8);
        for (int k = 0; k < 3; ++k) assert(((SiteFn)fn[k])((uint64_t)state, (uint64_t)row) == 277);  // not a boss: stock
        InterlockedExchange(&g_acd_scope, ACD_SCOPE_ALL);
        assert(((SiteFn)fn[1])((uint64_t)state, (uint64_t)row) == 177);       // scope all: everyone
        InterlockedExchange(&g_ea_pct, 100); assert(((SiteFn)fn[2])((uint64_t)state, (uint64_t)row) == 277);  // live back to stock
        ea = -3; memcpy(row + 0xEA, &ea, 2); InterlockedExchange(&g_ea_pct, 50);
        assert(((SiteFn)fn[0])((uint64_t)state, (uint64_t)row) == 74);        // <= 0 untouched
        AcdPublish(0, 0); InterlockedExchange(&g_acd_scope, ACD_SCOPE_BOSS);
        {   // (8) TASK #153902 fallback decide frame for EA -1 / no bit 19 attack rows
            static uint8_t r2[0x150], act[0x100], act2[0x100], rec[6][0x80];
            assert(EaNative(EA_BIT19, 200) && EaNative(EA_BIT19, 0) && !EaNative(EA_BIT19, -1) && !EaNative(0, 200) && !EaNative(0, -1));
            memset(r2, 0xFF, sizeof r2);                                    // every mark / block word unset (0xFFFF)
            int16_t w = 90; memcpy(r2 + 0x24, &w, 2);                       // mark -101 -> row+0x24 = 90
            uint32_t z = 0; memcpy(r2 + 0x18, &z, 4); uint16_t u0 = 0; memcpy(r2 + 0x04, &u0, 2);
            assert(EaRowMark(r2, -101) == 90 && EaRowMark(r2, -104) == -1 && EaRowMark(r2, 75) == 75 && EaRowMark(r2, -99) == -99);
            assert(!EaAttackRow(r2, 0) && EaAttackRow(r2, 2));
            uint16_t blk = 5, ff = 0xFFFF, great = 0x2000;
            memcpy(r2 + 0x13C, &blk, 2); assert(EaAttackRow(r2, 0)); memcpy(r2 + 0x13C, &ff, 2);
            memcpy(r2 + 0x04, &great, 2); assert(EaAttackRow(r2, 0)); memcpy(r2 + 0x04, &u0, 2);
            // records: 75 (reserve), 120 disabled (+0x19 0xFF), mark -101 = 90 (timed), 200 with +0x48 & 0x2000000 (off), 0x7FFF (motion end only)
            const int16_t ends[5] = {75, 120, -101, 200, 0x7FFF};
            const uint8_t kinds[5] = {2, 0xFF, 0, 0, 1};
            const uint64_t fl[5] = {0, 0, 0x40, 0x2000000, 0};
            const uint8_t* rp[6] = {rec[5]};                                // [0] = a record before 'first' (another row's: end 500)
            int16_t e500 = 500; memcpy(rec[5] + 0x0E, &e500, 2);
            for (int i = 0; i < 5; ++i) { memcpy(rec[i] + 0x0E, &ends[i], 2); rec[i][0x19] = kinds[i]; memcpy(rec[i] + 0x48, &fl[i], 8); rp[1 + i] = rec[i]; }
            assert(EaFallbackFrame(r2, rp + 1, 5) == 90 && EaFallbackFrame(r2, rp + 1, 1) == 75 && EaFallbackFrame(r2, rp + 2, 1) == -1);
            assert(EaFallbackFrame(r2, rp, 6) == 500 && EaFallbackFrame(r2, rp + 4, 2) == -1);
            // game shape: state+0xE8 -> action object (+0x20 row, u16 +0x4A own hitbox count, +0x50 record pointers, u16 +0x58 first / +0x5A count)
            uint64_t q = (uint64_t)r2; memcpy(act + 0x20, &q, 8);
            q = (uint64_t)rp; memcpy(act + 0x50, &q, 8);
            uint16_t first = 1, cnt = 5, nh = 3;
            memcpy(act + 0x58, &first, 2); memcpy(act + 0x5A, &cnt, 2); memcpy(act + 0x4A, &nh, 2);
            q = (uint64_t)act; memcpy(state + 0xE8, &q, 8);
            ap = (uint64_t)actor; memcpy(state + 0xE0, &ap, 8);
            AcdBoss yb; memset(&yb, 0, sizeof yb); yb.ai = 0x2222; yb.actor = (uint64_t)actor; yb.chr = 560912; strcpy(yb.name, "Yasha");
            AcdPublish(&yb, 1); InterlockedExchange(&g_ea_pct, 50);
            { int src = 0; assert(EaFallbackSafe((uint64_t)state, (uint64_t)r2, &src) == 90 && src == EA_SRC_RECORD); }
            assert(((SiteFn)fbit)((uint64_t)state, (uint64_t)r2) == 1077);                // bit 19 reported for the fallback row
            assert(((SiteFn)fn[0])((uint64_t)state, (uint64_t)r2) == 45 + 77);           // decide frame = own end 90 x 50%
            assert(strstr(g_last, "AGGREA: Yasha (chr 560912)") && strstr(g_last, "decide frame 90 -> 45 (pct 50, src fallback") &&
                   strstr(g_last, "EA -1 bit19 0"));
            assert(((SiteFn)fn[1])((uint64_t)state, (uint64_t)r2) == 45 + 77);           // 'past' test load: same frame
            // sub action: the row is [state+0x2E8]+0x20 (state+0xE8 holds another action) -> 4801C2 + 4801CC path
            memset(act2, 0, sizeof act2); q = (uint64_t)act2; memcpy(state + 0xE8, &q, 8); q = (uint64_t)act; memcpy(state + 0x2E8, &q, 8);
            assert(((SiteFn)fn[2])((uint64_t)state, (uint64_t)r2) == 45 + 77);
            InterlockedExchange(&g_ea_pct, 100);                                           // live back to stock: bit clear, jae = never
            assert(((SiteFn)fn[2])((uint64_t)state, (uint64_t)r2) == -1 && ((SiteFn)fbit)((uint64_t)state, (uint64_t)r2) == 77);
            InterlockedExchange(&g_ea_pct, 50); memset(state + 0x2E8, 0, 8); q = (uint64_t)act; memcpy(state + 0xE8, &q, 8);
            // not an attack row (no own hitbox, no block, not great): stock
            nh = 0; memcpy(act + 0x4A, &nh, 2);
            assert(((SiteFn)fbit)((uint64_t)state, (uint64_t)r2) == 77 && ((SiteFn)fn[0])((uint64_t)state, (uint64_t)r2) == -1 + 77);
            nh = 3; memcpy(act + 0x4A, &nh, 2);
            // the state's action is not this row: stock
            uint64_t other_row = (uint64_t)row; memcpy(act + 0x20, &other_row, 8);
            assert(((SiteFn)fbit)((uint64_t)state, (uint64_t)r2) == 77);
            q = (uint64_t)r2; memcpy(act + 0x20, &q, 8);
            // no own end frame (only the disabled record): stock
            first = 2; cnt = 1; memcpy(act + 0x58, &first, 2); memcpy(act + 0x5A, &cnt, 2);
            assert(((SiteFn)fbit)((uint64_t)state, (uint64_t)r2) == 77);
            {   // TASK #160312 second tier: no own record end -> the own last timed damaging hitbox end (action +0x40/+0x48/+0x4A), NOT scaled
                static uint8_t hb[5][192];
                const uint8_t* hp[6] = {hb[4]};                             // [0] = another row's hitbox before 'first' (end 400)
                const uint16_t hs[4] = {30, 60, 0xFFFF, 70}, he[4] = {0xFFFF, 66, 0xFFFF, 95}, hl[4] = {8, 0, 0, 0}, hpw[4] = {10, 12, 15, 0};
                uint16_t s400 = 390, e400 = 400, p1 = 1; memcpy(hb[4] + 0x08, &s400, 2); memcpy(hb[4] + 0x0A, &e400, 2); memcpy(hb[4] + 0x10, &p1, 2);
                for (int i = 0; i < 4; ++i) {   // 30+8 = 38 (length), 60..66, untimed (spawned object), 70..95 with no power / element (not a hit)
                    memcpy(hb[i] + 0x08, &hs[i], 2); memcpy(hb[i] + 0x0A, &he[i], 2); memcpy(hb[i] + 0x0C, &hl[i], 2); memcpy(hb[i] + 0x10, &hpw[i], 2);
                    hp[1 + i] = hb[i];
                }
                assert(EaHitEndFrame(hp + 1, 4) == 66 && EaHitEndFrame(hp + 1, 1) == 38 && EaHitEndFrame(hp + 3, 2) == -1 && EaHitEndFrame(hp, 5) == 400);
                uint16_t el = 3; memcpy(hb[3] + 0x12, &el, 2); assert(EaHitEndFrame(hp + 1, 4) == 95); el = 0; memcpy(hb[3] + 0x12, &el, 2);
                q = (uint64_t)hp; memcpy(act + 0x40, &q, 8);
                uint16_t hfirst = 1, hcnt = 4; memcpy(act + 0x48, &hfirst, 2); memcpy(act + 0x4A, &hcnt, 2);
                int src = 0; assert(EaFallbackSafe((uint64_t)state, (uint64_t)r2, &src) == 66 && src == EA_SRC_HIT);
                g_ea_last_row[0] = 0;
                assert(((SiteFn)fbit)((uint64_t)state, (uint64_t)r2) == 1077);           // bit 19 reported
                assert(((SiteFn)fn[0])((uint64_t)state, (uint64_t)r2) == 66 + 77);       // decide frame = last hit end 66, not 66 x 50%
                assert(strstr(g_last, "decide frame 66 -> 66 (pct 50, src fallback: own last hit end"));
                InterlockedExchange(&g_ea_pct, 100);
                assert(((SiteFn)fbit)((uint64_t)state, (uint64_t)r2) == 77 && ((SiteFn)fn[0])((uint64_t)state, (uint64_t)r2) == -1 + 77);  // stock
                InterlockedExchange(&g_ea_pct, 150);
                assert(((SiteFn)fbit)((uint64_t)state, (uint64_t)r2) == 77);           // calmer: never moves a row onto a decide frame
                InterlockedExchange(&g_ea_pct, 50);
                first = 1; cnt = 5; memcpy(act + 0x58, &first, 2); memcpy(act + 0x5A, &cnt, 2);
                src = 0; assert(EaFallbackSafe((uint64_t)state, (uint64_t)r2, &src) == 90 && src == EA_SRC_RECORD);  // a record end wins
                first = 2; cnt = 1; memcpy(act + 0x58, &first, 2); memcpy(act + 0x5A, &cnt, 2);
                memset(act + 0x40, 0, 8); memset(act + 0x48, 0, 2); nh = 3; memcpy(act + 0x4A, &nh, 2);  // back: no hitbox list
                assert(((SiteFn)fbit)((uint64_t)state, (uint64_t)r2) == 77);
            }
            first = 1; cnt = 5; memcpy(act + 0x58, &first, 2); memcpy(act + 0x5A, &cnt, 2);
            // not a boss: stock (scope boss)
            ap = (uint64_t)other; memcpy(state + 0xE0, &ap, 8);
            assert(((SiteFn)fbit)((uint64_t)state, (uint64_t)r2) == 77 && ((SiteFn)fn[0])((uint64_t)state, (uint64_t)r2) == 76);
            ap = (uint64_t)actor; memcpy(state + 0xE0, &ap, 8);
            // bit 19 set but EA -1 (Yoritomo phase 2 shape): fallback too, bit already set
            z = EA_BIT19; memcpy(r2 + 0x18, &z, 4);
            assert(((SiteFn)fbit)((uint64_t)state, (uint64_t)r2) == 1077 && ((SiteFn)fn[0])((uint64_t)state, (uint64_t)r2) == 122);
            // no bit 19 but EA > 0 ('nobit': EA is never read natively): the fallback frame, not EA
            z = 0; memcpy(r2 + 0x18, &z, 4); int16_t e80 = 80; memcpy(r2 + 0xEA, &e80, 2);
            assert(((SiteFn)fbit)((uint64_t)state, (uint64_t)r2) == 1077 && ((SiteFn)fn[0])((uint64_t)state, (uint64_t)r2) == 122);
            // an EA row (bit 19, EA 200) keeps lever 4 exactly: bit from the data, EA x 50%
            g_ea_last_row[0] = 0;
            z = EA_BIT19; memcpy(r2 + 0x18, &z, 4); int16_t e200 = 200; memcpy(r2 + 0xEA, &e200, 2);
            assert(((SiteFn)fbit)((uint64_t)state, (uint64_t)r2) == 1077 && ((SiteFn)fn[0])((uint64_t)state, (uint64_t)r2) == 177);
            assert(strstr(g_last, "decide frame 200 -> 100 (pct 50, src EA)"));
            // EA 0 with bit 19: decides from frame 0 already, untouched
            int16_t e0 = 0; memcpy(r2 + 0xEA, &e0, 2);
            assert(((SiteFn)fn[0])((uint64_t)state, (uint64_t)r2) == 77);
            // regression #154037: pct >= 100 ('calmer', 200) never takes the fallback: EA -1 / no bit 19 row stays stock, fb 0
            assert(!EaFallbackOn(100) && !EaFallbackOn(200) && !EaFallbackOn(0) && EaFallbackOn(50) && EaFallbackOn(99));
            int16_t em1 = -1; memcpy(r2 + 0xEA, &em1, 2); z = 0; memcpy(r2 + 0x18, &z, 4);
            InterlockedExchange(&g_ea_pct, 200);
            { int fb = 7, isb; AcdBoss bb; assert(EaDecide((uint64_t)state, (uint64_t)r2, &fb, &isb, &bb) == -1 && fb == 0); }
            assert(((SiteFn)fbit)((uint64_t)state, (uint64_t)r2) == 77 && ((SiteFn)fn[0])((uint64_t)state, (uint64_t)r2) == -1 + 77);
            z = EA_BIT19; memcpy(r2 + 0x18, &z, 4);                                        // bit 19 + EA -1 at pct 200: stock too
            { int fb = 7, isb; AcdBoss bb; assert(EaDecide((uint64_t)state, (uint64_t)r2, &fb, &isb, &bb) == -1 && fb == 0); }
            assert(((SiteFn)fbit)((uint64_t)state, (uint64_t)r2) == 1077 && ((SiteFn)fn[0])((uint64_t)state, (uint64_t)r2) == -1 + 77);
            memcpy(r2 + 0xEA, &e200, 2);                                                   // EA row at pct 200: lever 4 still scales (later)
            assert(((SiteFn)fn[0])((uint64_t)state, (uint64_t)r2) == 400 + 77);
            InterlockedExchange(&g_ea_pct, 100);                                           // pct 100 = stock values
            memcpy(r2 + 0xEA, &em1, 2); z = 0; memcpy(r2 + 0x18, &z, 4);
            assert(((SiteFn)fbit)((uint64_t)state, (uint64_t)r2) == 77 && ((SiteFn)fn[0])((uint64_t)state, (uint64_t)r2) == -1 + 77);
            InterlockedExchange(&g_ea_pct, 50);
            memset(state + 0xE8, 0, 8); AcdPublish(0, 0);
            printf("ea fallback: ok\n");
        }
        // a load that does not match v2.02 fails closed, nothing patched
        g_ea_state = 0; memcpy(img + 0x48008D, kEaLoad[0], 7); memcpy(img + 0x4800D4, kEaLoad[1], 7); img[0x4801CC] = 0xCC;
        assert(EaInstall(50) == 0 && g_ea_state == -1 && img[0x48008D] == 0x0F && strstr(g_last, "4801CC mismatch"));
        // TASK #153902: a bit-19 test that does not match (here: 480105 still patched from the first install) fails closed too
        memcpy(img + 0x4801CC, kEaLoad[2], 7); g_ea_state = 0;
        assert(EaInstall(50) == 0 && g_ea_state == -1 && img[0x48008D] == 0x0F && strstr(g_last, "bit-19 test 480105 mismatch"));
        // Boss Rush move cancelling: armed at stock (pct 100 = the game's own values), then set live and back; an armed hook is kept
        memcpy(img + 0x480105, kEaBit[0], 8); memcpy(img + 0x4801C2, kEaBit[1], 8); g_ea_state = 0;
        assert(EaArmStock() == 1 && g_ea_state == 1 && g_ea_pct == 100 && img[0x48008D] == 0xE8 && strstr(g_last, "AGGREA: installed pct=100"));
        assert(EaSetLive(60) == 1 && g_ea_pct == 60 && EaSetLive(5) == 1 && g_ea_pct == 10 && EaSetLive(100) == 1 && g_ea_pct == 100);
        InterlockedExchange(&g_ea_pct, 80); assert(EaArmStock() == 1 && g_ea_pct == 80);  // an ini pct already installed is not reset
        InterlockedExchange(&g_ea_pct, 100);
        printf("decide frame live (Boss Rush): ok\n");
        {   // Boss Rush move-cancel lockout (ea_gate_calc.h): per boss each new attack row rolls the chance; after an early one, stock for
            // the early frame's time + the cooldown. Off (100 / 0) = AttackRecoveryPct alone; at pct 100 the gate is never reached.
            EaGate g; memset(&g, 0, sizeof g); g.chance = 100; g.cdMs = 0; g.rnd = 7;
            assert(EaGateOff(100, 0) && !EaGateOff(99, 0) && !EaGateOff(100, 1));
            assert(EaGateStep(&g, 1, 0x10, 30, 0, 0) == 1 && !g.s[0].actor);        // off: always, no table
            g.chance = 0; g.cdMs = 0;
            assert(EaGateStep(&g, 1, 0x10, 30, 0, 0) == 0 && g.s[0].attacks == 1 && g.s[0].rolledNo == 1);
            g.chance = 100; g.cdMs = 1000;
            assert(EaGateStep(&g, 1, 0x10, 30, 0, 0) == 0 && g.s[0].attacks == 1);   // a known row keeps its decision
            assert(EaGateStep(&g, 1, 0x20, 60, 100, 0) == 1 && g.s[0].cdUntil >= 100 + 1000 + 750 && g.s[0].cdUntil <= 100 + 1000 + 1250);  // early at 60 frames = 1 s, then 1 s +-25 % (test10)
            const uint64_t cd1 = g.s[0].cdUntil;
            assert(EaGateStep(&g, 1, 0x10, 30, 200, 0) == 0);                        // main / sub rows alternate: no new roll
            assert(EaGateStep(&g, 1, 0x20, 60, 200, 0) == 1);
            assert(EaGateStep(&g, 1, 0x30, 60, cd1 - 1, 0) == 0 && g.s[0].held == 1);  // inside the cooldown: stock
            assert(EaGateStep(&g, 1, 0x40, 60, cd1, 0) == 1 && g.s[0].early == 2); // over: early again
            assert(EaGateStep(&g, 2, 0x30, 60, 2100, 0) == 1 && g.s[1].actor == 2); // another boss has its own cooldown
            for (int i = 3; i < 3 + EA_GATE_MAX; ++i) EaGateStep(&g, (uint64_t)i, 0x50, 1, 0, 0);
            assert(EaGateStep(&g, 99, 0x60, 1, 99999, 0) == 0);                     // a full table = stock
            EaGateClear(&g); assert(!g.s[0].actor);
            g.chance = 40; g.cdMs = 0; int yes = 0;
            for (int i = 0; i < 4000; ++i) { yes += EaGateStep(&g, 5, (uint64_t)(0x1000 + i), 0, (uint64_t)i * 10, 0); }
            assert(yes > 2050 && yes < 2450);  // test10 ramp: 40 %, then 70 %, then 100 % -> one cancel per 1.78 attacks (~56 %)
            assert(EaGateRampPct(40, 0) == 40 && EaGateRampPct(40, 1) == 70 && EaGateRampPct(40, 2) == 100 && EaGateRampPct(40, 9) == 100 && EaGateRampPct(0, 5) == 0);
            {   // test10 rhythm: 6 h of attacks 1.2 .. 4 s apart per tier (chance / cooldown 15 / 12000, 25 / 9000, 35 / 7000), early frame 60
                // (1 s). Every gap between two cancels is >= the jittered cooldown's low end and <= its high end + 3 attacks: no clumps, no droughts.
                static const int tc[3][2] = {{15, 12000}, {25, 9000}, {35, 7000}};
                for (int k = 0; k < 3; ++k) {
                    EaGate h; memset(&h, 0, sizeof h); h.chance = tc[k][0]; h.cdMs = tc[k][1]; h.rnd = 0x1234u + (uint32_t)k;
                    uint32_t ar = 99u + (uint32_t)k; uint64_t t = 0, last = 0, gmin = ~0ull, gmax = 0; int n = 0;
                    for (int i = 0; i < 20000; ++i) {
                        t += 1200 + EaGateRand(&ar) % 2801u;
                        if (EaGateStep(&h, 7, (uint64_t)(0x100000 + i), 60, t, 0)) {
                            if (n++) { const uint64_t d = t - last; gmin = d < gmin ? d : gmin; gmax = d > gmax ? d : gmax; }
                            last = t;
                        }
                    }
                    const uint64_t lo = 1000 + (uint64_t)tc[k][1] * 75 / 100, hi = 1000 + (uint64_t)tc[k][1] * 125 / 100 + 3 * 4000;
                    printf("cancel rhythm %d %% / %d ms: %d cancels, gaps %llu .. %llu ms (bounds %llu .. %llu)\n", tc[k][0], tc[k][1], n, gmin, gmax, lo, hi);
                    assert(n > 100 && gmin >= lo && gmax <= hi);
                }
            }
            // through the hook: boss row 200, pct 50 -> 100 early / 200 stock (+ live ecx 77); the bit-19 site too
            AcdPublish(&eb, 1); InterlockedExchange(&g_ea_pct, 50);
            static uint8_t rowB[sizeof row];
            ea = 200; memcpy(row + 0xEA, &ea, 2); f18 = EA_BIT19; memcpy(row + 0x18, &f18, 4); ap = (uint64_t)actor; memcpy(state + 0xE0, &ap, 8);
            memcpy(rowB, row, sizeof row);
            assert(((SiteFn)fn[0])((uint64_t)state, (uint64_t)row) == 177);                       // lockout off: as before
            assert(EaSetGate(0, 0) == 1 && strstr(g_last, "cancel lockout 100 % / 0 ms -> 0 % / 0 ms"));
            assert(((SiteFn)fn[0])((uint64_t)state, (uint64_t)row) == 277 && ((SiteFn)fn[1])((uint64_t)state, (uint64_t)row) == 277);  // chance 0: stock
            assert(EaSetGate(100, 15000) == 1);
            assert(((SiteFn)fn[0])((uint64_t)state, (uint64_t)row) == 177);                       // rolled early
            assert(((SiteFn)fn[1])((uint64_t)state, (uint64_t)rowB) == 277);                      // next attack inside the cooldown: stock
            assert(((SiteFn)fn[0])((uint64_t)state, (uint64_t)row) == 177);                       // the early row stays early
            ap = (uint64_t)other; memcpy(state + 0xE0, &ap, 8);
            assert(((SiteFn)fn[0])((uint64_t)state, (uint64_t)row) == 277);                       // not a boss: stock, no slot
            ap = (uint64_t)actor; memcpy(state + 0xE0, &ap, 8);
            assert(EaGateReport("test fight") == 1 && strstr(g_last, "AGGREA cancels: Yoritomo (chr 2869): 2 attacks, 1 early (50 %)") && strstr(g_last, "1 held by the 15000 ms cooldown"));
            assert(!g_ea_gate.s[0].actor);                                                       // cleared after the report
            assert(EaSetGate(100, 0) == 1 && strstr(g_last, "off: every attack may cancel"));
            assert(((SiteFn)fn[0])((uint64_t)state, (uint64_t)rowB) == 177 && !g_ea_gate.s[0].actor);  // off again: no table
            InterlockedExchange(&g_ea_pct, 100); AcdPublish(0, 0);
            printf("move-cancel lockout: ok\n");
        }
        {   // [BossAI] RushMoveCancel = 1 (default): the hook armed at AttackRecoveryPct 100 is the stock game. All five patched sites return
            // exactly what the native instructions give (movsx of row+0xEA; the bit-19 test of row+0x18), for bosses and everyone else,
            // both scopes, every sign / bit pattern; the live rcx survives; nothing is logged.
            AcdPublish(&eb, 1);
            static const int16_t eas[] = {-32768, -101, -3, -1, 0, 1, 80, 200, 32767};
            static const uint32_t f18s[] = {0, EA_BIT19, 0xFFFFFFFFu, EA_BIT19 | 0x123u, ~EA_BIT19};
            const uint64_t who[2] = {(uint64_t)actor, (uint64_t)other};
            const int logs0 = g_nlog;
            int n = 0;
            for (int sc = 0; sc < 2; ++sc) {
                InterlockedExchange(&g_acd_scope, sc ? ACD_SCOPE_ALL : ACD_SCOPE_BOSS);
                for (int w = 0; w < 2; ++w)
                    for (size_t i = 0; i < sizeof eas / sizeof eas[0]; ++i)
                        for (size_t j = 0; j < sizeof f18s / sizeof f18s[0]; ++j) {
                            memcpy(row + 0xEA, &eas[i], 2); memcpy(row + 0x18, &f18s[j], 4); memcpy(state + 0xE0, &who[w], 8);
                            const int native = (int)eas[i] + 77, bit = (f18s[j] & EA_BIT19) != 0;
                            assert(((SiteFn)fn[0])((uint64_t)state, (uint64_t)row) == native);                 // 48008D
                            assert(((SiteFn)fn[1])((uint64_t)state, (uint64_t)row) == native);                 // 4800D4
                            assert(((SiteFn)fn[2])((uint64_t)state, (uint64_t)row) == (bit ? native : -1));   // 4801C2 + 4801CC
                            assert(((SiteFn)fbit)((uint64_t)state, (uint64_t)row) == (bit ? 1000 : 0) + 77);   // 480105
                            n += 4;
                        }
            }
            assert(g_nlog == logs0);
            InterlockedExchange(&g_acd_scope, ACD_SCOPE_BOSS); AcdPublish(0, 0);
            ea = 200; memcpy(row + 0xEA, &ea, 2); f18 = EA_BIT19; memcpy(row + 0x18, &f18, 4); ap = (uint64_t)actor; memcpy(state + 0xE0, &ap, 8);
            printf("decide frame stock at 100 (RushMoveCancel arm): %d site checks ok\n", n);
        }
        {   // the arm at 100 on a build whose sites do not match: nothing patched, one AGGREA log line, no pattern-skip report
            g_ea_state = 0; memcpy(img + 0x48008D, kEaLoad[0], 7);                // 4800D4 is still our call: not the game's bytes
            const int ps0 = g_pskip.count[0] + g_pskip.count[1] + g_pskip.dropped[0] + g_pskip.dropped[1];
            assert(EaArmStock() == 0 && g_ea_state == -1 && img[0x48008D] == 0x0F && strstr(g_last, "4800D4 mismatch"));
            assert(g_pskip.count[0] + g_pskip.count[1] + g_pskip.dropped[0] + g_pskip.dropped[1] == ps0);
            printf("decide frame arm skipped on a mismatching build: ok\n");
        }
        printf("decide frame hook: ok\n");
    }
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
