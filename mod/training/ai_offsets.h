// ai_offsets.h - the behaviour an enemy's AI is in (AI controller; 1AA8 on 2.02, 1AE8 on 3.00.x, 1AEC on 3.01.01), read out of two functions of the
// game that use it. 0 = not known: shown as -1. Shown in the logs only, nothing decides on it.
#pragma once
#include "../common/game_field.h"
static uint32_t AiOffBehaviour(void) {
    static volatile LONG off;
    if (!off) InterlockedExchange(&off, (LONG)GameField2(Grva(0x27D2AE), 7, Grva(0x27D448), 9));
    return (uint32_t)off;
}
static int AiBehaviour(uint64_t ai) { const uint32_t o = AiOffBehaviour(); return o ? *(volatile int*)(ai + o) : -1; }  // inside the caller's __try
