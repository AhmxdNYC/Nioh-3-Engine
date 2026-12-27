// group_all_test.c - TASK #158690 [BossAI] GroupTurnsTogether (enemyai/boss_ai_cd.h GtAllRole/GtPromote/GtOtherAttacked/GtAllInstall).
// No game access: fake brain memory and a fake A83D4 site with the real 15 prologue bytes.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdarg.h>
#include <windows.h>
static char g_last[512];
static void Log(const char* f, ...) { va_list a; va_start(a, f); vsnprintf(g_last, sizeof g_last, f, a); va_end(a); }
static uintptr_t B;
static uintptr_t Grva(uintptr_t r) { return r; }
#include "../boss_ai_cd.h"
static int g_stub_calls; static uint8_t g_stub_flag;
static uint64_t U64(const uint8_t* p) { uint64_t v; memcpy(&v, p, 8); return v; }
static uint8_t Stub(uint64_t brain, uint8_t flag) { (void)brain; g_stub_calls++; g_stub_flag = flag; return 1; }
int main(void) {
    // roles: 2/3 -> 1, 0 and 1 unchanged
    assert(GtAllRole(0) == 0 && GtAllRole(1) == 1 && GtAllRole(2) == 1 && GtAllRole(3) == 1);
    // promote writes only the role field of the brain, and nothing at all while that field is not known
    enum { GT_OFF_ROLE = 0x1AA4 };
    static uint8_t brain[0x2000]; memset(brain, 0xAB, sizeof brain);
    *(int*)(brain + GT_OFF_ROLE) = 3;
    GtPromote((uint64_t)brain); assert(*(int*)(brain + GT_OFF_ROLE) == 3 && !g_gt_promoted);
    B = (uintptr_t)calloc(1, 0x300000);  // no countdown there
    GtSetAll(1); assert(!GtAllInstall() && g_gt_all_state == -1 && !g_gt_all && strstr(g_last, "nothing is written")); g_gt_all_state = 0; free((void*)B);
    g_ai_off.role = GT_OFF_ROLE; GtPromote((uint64_t)brain);
    assert(*(int*)(brain + GT_OFF_ROLE) == 1 && g_gt_promoted == 1);
    assert(brain[GT_OFF_ROLE - 1] == 0xAB && brain[GT_OFF_ROLE + 4] == 0xAB);
    *(int*)(brain + GT_OFF_ROLE) = 0; GtPromote((uint64_t)brain);
    assert(*(int*)(brain + GT_OFF_ROLE) == 0 && g_gt_promoted == 1);   // not in a group: untouched
    // install: off -> not hooked; prologue mismatch -> fail closed and toggle cleared
    static uint8_t img[0x100000];
    B = (uintptr_t)img - GT_ALL_RVA + 0x100;
    uint8_t* site = img + 0x100;
    memset(site, 0xCC, 64);
    GtSetAll(0); assert(GtAllInstall() == 0 && g_gt_all_state == 0);
    GtSetAll(1); assert(GtAllInstall() == 0 && g_gt_all_state == -1 && !g_gt_all && strstr(g_last, "prologue mismatch"));
    // good prologue: site gets mov rax, GtOtherAttacked; jmp rax; trampoline starts with the 15 saved bytes then jmp [rip] -> site+15
    g_gt_all_state = 0;
    memcpy(site, kGtAllPrologue, sizeof kGtAllPrologue);
    GtSetAll(1); assert(GtAllInstall() == 1 && g_gt_all_state == 1 && strstr(g_last, "GTALL: installed"));
    assert(site[0] == 0x48 && site[1] == 0xB8 && U64(site + 2) == (uint64_t)GtOtherAttacked && site[10] == 0xFF && site[11] == 0xE0);
    assert(site[12] == 0x90 && site[14] == 0x90);
    const uint8_t* tr = (const uint8_t*)g_gt_other_orig;
    assert(!memcmp(tr, kGtAllPrologue, 15) && tr[15] == 0xFF && tr[16] == 0x25 && U64(tr + 21) == (uint64_t)(site + 15));
    assert(GtAllInstall() == 1);  // idempotent
    // on: the veto check answers no and never calls the game; off: passes through with the caller's flag
    g_gt_other_orig = Stub;
    assert(GtOtherAttacked(0x1234, 1) == 0 && g_stub_calls == 0 && g_gt_freed == 1);
    GtSetAll(0);
    assert(GtOtherAttacked(0x1234, 0) == 1 && g_stub_calls == 1 && g_stub_flag == 0);
    assert(GtOtherAttacked(0x1234, 1) == 1 && g_stub_calls == 2 && g_stub_flag == 1);
    printf("group_all_test: PASS\n");
    return 0;
}
