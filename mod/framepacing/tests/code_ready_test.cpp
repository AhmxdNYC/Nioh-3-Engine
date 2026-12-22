// code_ready_test.cpp - Frame Pacing starts once all of the game's code is unpacked (shared/code_ready.h). Built by run_code_ready.py.
#include "../fp_scan.h"
#include "../rvas_gen.h"
// Group Think's three places, the 120 fps mode setter, frame overlap's highest place
static const uint32_t kNeed[] = {0x23D8178, 0x23D819E, 0x23D81A3, 0x1334980, 0x32FE938};
#define VERIFY 1
#include "../../shared/tests/code_ready_body.h"
