// charhelp_calc.h - the help loop of CharHelpWait (see charhelp.h). Pure: the engine calls are passed in, so
// tests/charhelp_test.cpp runs it against a fake job pool.
#pragma once
#include <cstdint>

namespace charhelp {

struct LoopResult {
    uint32_t steps = 0;     // engine help steps called
    bool eventSet = false;  // the join event was already set when the loop ended (the stock wait then returns at once)
    bool timedOut = false;  // the time limit ended the loop
};

// isSet(): the join event's signalled byte (a lock-free hint; the stock wait reads it again under its lock).
// step(): one engine help step (JobHelpStep 403A0 with the same pool, group and mode the phase-5 join uses).
// elapsedUs(): microseconds since the loop started.
template <class IsSet, class Step, class ElapsedUs>
LoopResult HelpUntilSet(IsSet isSet, Step step, ElapsedUs elapsedUs, uint32_t limitUs, uint32_t maxSteps) {
    LoopResult r;
    for (;;) {
        if (isSet()) {
            r.eventSet = true;
            return r;
        }
        if (r.steps >= maxSteps || elapsedUs() >= limitUs) {
            r.timedOut = true;
            return r;
        }
        step();
        ++r.steps;
    }
}

}  // namespace charhelp
