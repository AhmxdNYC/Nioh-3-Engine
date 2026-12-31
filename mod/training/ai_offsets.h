// ai_offsets.h - the behaviour an enemy's AI is in (AI controller; 1AA8 on 2.02, 1AE8 on 3.00.x, 1AEC on 3.01.01), read out of two functions of the
// game that use it. 0 = not known: shown as -1. Shown in the logs only, nothing decides on it.
// And his plans: which one he follows, and the waiting time of each before he may take it again (moves/move_combo.h writes there). Same rule: not proven
// by two places of the game's code = not used.
#pragma once
#include "../common/game_field.h"
static uint32_t AiOffBehaviour(void) {
    static volatile LONG off;
    if (!off) InterlockedExchange(&off, (LONG)GameField2(Grva(0x27D2AE), 7, Grva(0x27D448), 9));
    return (uint32_t)off;
}
static int AiBehaviour(uint64_t ai) { const uint32_t o = AiOffBehaviour(); return o ? *(volatile int*)(ai + o) : -1; }  // inside the caller's __try
typedef struct { uint32_t plan, count, wait; } AiPlanOff;  // in [AI controller + 0x50]: s16 current plan, u8 number of plans, float* waiting time of each
static AiPlanOff AiReadPlans(void) {  // 0 = not proven
    const uint32_t set = Grva(0x4A0D45), init = Grva(0x49DB18), get = Grva(0x49FEA0);
    const AiPlanOff o = {GameField2(set, 3, Grva(0x2760DF), 3), GameField2(get, 7, init, 4), GameField2(get, 18, init, 11)};
    return o;
}
static const AiPlanOff* AiOffPlans(void) {
    static AiPlanOff o; static volatile LONG st;  // 1 = proven, -1 = not on this version
    if (!st) {
        o = AiReadPlans();
        InterlockedExchange(&st, o.plan && o.count && o.wait ? 1 : -1);
    }
    return st > 0 ? &o : 0;
}
