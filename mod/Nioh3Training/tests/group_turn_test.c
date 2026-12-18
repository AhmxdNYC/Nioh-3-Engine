// group_turn_test.c - TASK #157091 [BossAI] GroupTurnLog event classifier (src/boss_ai/boss_ai_cd.h GtStep/GtFind). No game access.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>
#include <windows.h>
static char g_last[512];
static void Log(const char* f, ...) { va_list a; va_start(a, f); vsnprintf(g_last, sizeof g_last, f, a); va_end(a); }
static uint8_t* B;
static uintptr_t Grva(uintptr_t r) { return r; }
#include "../../training/boss_ai/boss_ai_cd.h"
static GtRead R(int role, int timer, int want) { GtRead r = {role, timer, want, 3, 2, 1, 600}; return r; }
int main(void) {
    GtSlot t[2]; memset(t, 0, sizeof t); int fresh;
    GtSlot* s = GtFind(t, 2, 0x1000, 10, &fresh); assert(fresh);
    GtRead a = R(1, 500, 0), b = R(1, 497, 0);
    assert(GtStep(s, fresh, &a, &b) == GT_EV_NEW);
    s = GtFind(t, 2, 0x1000, 20, &fresh); assert(!fresh);
    a = R(1, 497, 0); b = R(1, 494, 0); assert(GtStep(s, 0, &a, &b) == 0);           // counting down
    a = R(1, 0, 0); b = R(1, 600, 0); assert(GtStep(s, 0, &a, &b) == GT_EV_READY);   // expiry: timer <- cancel value, no reload
    a = R(1, 600, 1); b = R(1, 600, 1); assert(GtStep(s, 0, &a, &b) == GT_EV_GRANT); // latch turned into want
    a = R(1, 600, 0); b = R(1, 600, 0); assert(GtStep(s, 0, &a, &b) == GT_EV_VETO);  // Groupthink cancel: want 0, timer = +0x14C
    a = R(1, 600, 1); b = R(1, 600, 1); assert(GtStep(s, 0, &a, &b) == GT_EV_GRANT);
    a = R(1, 820, 0); b = R(1, 817, 0); assert(GtStep(s, 0, &a, &b) == GT_EV_USED);  // attack: reload +0x134 + rand
    a = R(2, 817, 0); b = R(2, 815, 0); assert(GtStep(s, 0, &a, &b) == GT_EV_ROLE);  // re-deal
    a = R(2, 300, 0); b = R(2, 900, 0); assert(GtStep(s, 0, &a, &b) == GT_EV_USED);  // reload inside the tick
    // Ally #160644: reload inside the tick with want held at 1 = re-roll while waiting, not an attack; counted, no USED.
    a = R(1, 300, 1); b = R(1, 300, 1); assert(GtStep(s, 0, &a, &b) == (GT_EV_ROLE | GT_EV_GRANT));
    a = R(1, 300, 1); b = R(1, 450, 1); assert(GtStep(s, 0, &a, &b) == GT_EV_REROLL); assert(s->rerolls == 1);
    a = R(1, 200, 1); b = R(1, 470, 1); assert(GtStep(s, 0, &a, &b) == GT_EV_REROLL); assert(s->rerolls == 2);
    a = R(1, 900, 0); b = R(1, 897, 0); assert(GtStep(s, 0, &a, &b) == GT_EV_USED);   // the real swing: want 1 -> 0 with a reload
    a = R(1, 300, 1); b = R(1, 300, 1); GtStep(s, 0, &a, &b);
    a = R(1, 300, 1); b = R(1, 900, 0); assert(GtStep(s, 0, &a, &b) == GT_EV_USED);   // want drops inside the tick with a reload = swing
    assert(!strcmp(GtWhy(GT_EV_VETO | GT_EV_GRANT), "cancelled (another enemy attacking)"));
    GtSlot* s2 = GtFind(t, 2, 0x2000, 30, &fresh); assert(fresh && s2 != s);
    GtSlot* s3 = GtFind(t, 2, 0x3000, 40, &fresh); assert(fresh && s3->ai == 0x3000);  // evicts the least recently seen
    printf("group_turn_test: PASS\n");
    return 0;
}
