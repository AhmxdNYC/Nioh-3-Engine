// #177453 / #177454: one AIDEC line when the boss AI decides, separate from the ACTLOG
// move-start line. Triggers: plan index (algo+0x1426, notes/boss-ai-ktbt.md Algo_StartPlan),
// a new AI request (action state +0x2E4, notes/boss-ai-action.md), or a new chosen attack
// (combo brain live+0xB100 cache +0xB8 valid / +0xBA set / +0xBC index into record +0x00,
// 35EF04). Timers ride on that line. They are not already logged while AttackCooldownPct
// stays 100 (ATKT is off). A timer-only change does not log.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    int ok;
    int plan;    // algo+0x1426, -1 = none
    int beh;     // algo+0x1AA8, shown, not a trigger
    int req;     // state+0x2E4, -1 = none
    int attack;  // chosen action id, -1 = none
    int idx;     // which of the 6 candidates
    int atk;     // algo+0xF9C attack spacing timer
    float recast;
    float t1554, t1930, t1938, t1558, t1568, t1db8, t192c;
} AiDecSnap;

// 1 = emit a line. Clearing a request or an attack is not a new pick.
static int AiDecWant(const AiDecSnap* prev, const AiDecSnap* now) {
    if (!now || !now->ok) return 0;
    if (now->plan < 0 && now->req < 0 && now->attack < 0) return 0;
    if (!prev) return 1;
    if (now->plan != prev->plan) return 1;
    if (now->req >= 0 && now->req != prev->req) return 1;
    if (now->attack >= 0 && now->attack != prev->attack) return 1;
    return 0;
}

static int AiDecFormat(char* out, size_t cap, const char* name, uint32_t chr, const AiDecSnap* s) {
    const char* who = (name && name[0]) ? name : "boss";
    char plan[16], req[16], atk[40], rec[16];
    if (s->plan >= 0) snprintf(plan, sizeof plan, "%d", s->plan); else snprintf(plan, sizeof plan, "none");
    if (s->req >= 0) snprintf(req, sizeof req, "%d", s->req); else snprintf(req, sizeof req, "none");
    if (s->attack >= 0) snprintf(atk, sizeof atk, "0x%X idx %d", s->attack, s->idx); else snprintf(atk, sizeof atk, "none");
    if (s->recast >= 0.f) snprintf(rec, sizeof rec, "%.2f", s->recast); else snprintf(rec, sizeof rec, "na");
    return snprintf(out, cap,
        "AIDEC %s (chr %u) plan %s beh %d req %s attack %s | timers atk %d recast %s 1554 %.2f 1930 %.2f 1938 %.2f 1558 %.2f 1568 %.2f 1DB8 %.2f 192C %.2f",
        who, chr, plan, s->beh, req, atk, s->atk, rec, s->t1554, s->t1930, s->t1938, s->t1558, s->t1568, s->t1db8, s->t192c);
}
