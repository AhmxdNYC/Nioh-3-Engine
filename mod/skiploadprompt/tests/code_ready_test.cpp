// code_ready_test.cpp - Skip Load Prompt changes the game's code once all of it is unpacked (shared/code_ready.h). Built by run_code_ready.py.
#include "../rvas_gen.h"
// the wait of the defeat screen, the game's own test for a defeat, the two places of the start logos
static const uint32_t kNeed[] = {0x223A22A, 0x5508F0, 0x27DBF38, 0x27DC36A};
#define VERIFY 1
#include "../../shared/tests/code_ready_body.h"
