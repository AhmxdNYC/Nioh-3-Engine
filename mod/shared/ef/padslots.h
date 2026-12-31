// padslots.h - X1's pad reads (mod/perf/padslots.cpp); its settings and install step are in cpucaves.
#pragma once
#include "../../common/pad_search.h"

extern "C" {
DWORD WINAPI hookPadRead(DWORD slot, void* state);
extern uint32_t x1_enable, x1_skip, x1_pass;
extern uint64_t x1_pmgr, x1_iat;
}

namespace padslots {
extern DWORD settleMs;              // this long after its first pad read the game asks every slot itself
bool Start(padsearch::Read read);   // read = XInput's own XInputGetState. false = the game goes on asking itself
padsearch::Search& SearchForTest();
}  // namespace padslots
