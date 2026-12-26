// fight_clock.h - is the fight held right now? Asked of the Frames tool (shared/abi/frames_abi.h v2, clock_state): whoever holds it says so there, and
// the answer names nobody. No Frames tool, or an older one: 0, nothing holds it. C and C++.
#ifndef N3_FIGHT_CLOCK_H
#define N3_FIGHT_CLOCK_H
#include "../shared/abi/frames_abi.h"
static inline int N3FightClock(const N3FramesApi* f) { return f && N3_SVC_HAS(f, N3FramesApi, clock_state) && f->clock_state ? f->clock_state() : 0; }
#endif
