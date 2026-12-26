// stagewait.h - SJW: the stage worker that waits for the sync job sleeps instead of asking over and over ([Patches] SJW, off by default).
// Once a frame one stage worker (12DCDF0) waits up to 2 ms for a flag byte. The game's loop looks for a job, finds none and reads the clock,
// again and again: 0.07-0.09 of a core in the saved profiles of 3.00.02 (standing, walking, fighting), about 1 % of the game's CPU time.
// Now it looks for a job once like before, then sleeps on the flag; the three places that clear the flag wake it. The loop and its 2 ms
// limit stay the game's. A job that arrives during that sleep is left to the other workers, so with fewer than 3 the game's way stays.
// A PC that wakes it too late (coarse timer) gets the game's way back by itself.
#pragma once
#include <cstdint>
#ifndef SJW_TEST
#include "../ef_feature.h"
#endif

extern "C" {  // stagewait.asm
void caveSjwWakeAL();
void caveSjwWakeBL();
extern uint32_t sjw_waiting;
extern uint64_t sjw_flag, sjw_wake, sjw_wakes;
}
extern "C" void SjwWait(void* job);

namespace stagewait {

constexpr uint32_t kMinWorkers = 3;
constexpr uint32_t kSleepMs = 1;
constexpr int kLateLimit = 8;  // that many sleeps over 2 ms, each in-time one takes one back: too coarse, off

struct Counts {
    uint32_t calls, slept, woken, late, few;
};
struct Api {
    void (*stock)(void* job);                                            // the game's "run a job or step back"
    int(__stdcall* wait)(volatile void*, void*, size_t, unsigned long);  // WaitOnAddress
    void(__stdcall* wake)(void*);                                        // WakeByAddressAll
};
void Init(volatile uint8_t* flag, const Api& api);
extern volatile long enabled, gaveUp;
Counts Count();

#ifndef SJW_TEST
struct Settings {
    int sjw = 0;  // 2 = installed, switched off
};
extern Settings set;
extern const ef::Feature kSJW;
#endif

}  // namespace stagewait
