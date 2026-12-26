// clothsolve.h - CLS: the game's cloth / soft body solver, same results with less work ([Patches] CLS).
// The solver moves every point with four separate numbers (x, y, z and a fourth) and asks a library function for each square root. Walking
// in 3.00.02 it was 4.6 ms of CPU time per frame, summed over the worker threads (12-23, 6 cores). Three loops do all four numbers in one
// instruction: distance constraints (44BBC), bend constraints (45310) and the box around all points (403048). Same operations in the same
// order per number, so every result is the same bit for bit: tests/run_clothsolve_harness.py compares with the game's own code.
#pragma once
#include "../ef_feature.h"

extern "C" {  // clothsolve.asm
void caveClsDistance();
void caveClsBend();
void caveClsBox();
}

namespace clothsolve {

struct Settings {
    int cls = 1;  // 2 = installed, switched off
};
extern Settings set;
extern const ef::Feature kCLS;

}  // namespace clothsolve
