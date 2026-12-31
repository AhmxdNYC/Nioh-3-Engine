// code_ready_test.cpp - Saves starts once all of the game's code is unpacked (shared/code_ready.h). Built by run_code_ready.py.
#include "../rvas_gen.h"
// the game manager, its highest addresses (not 85960: it has the bytes of OLD_SPOT)
static const uint32_t kNeed[] = {0x45B9E40, 0x1C205A4, 0x44C91D0};
#define VERIFY 1
// the title gate's code: all that older versions waited for
#define OLD_SPOT "48 8B 15 ?? ?? ?? ?? 33 C0 48 85 D2 74 1C 4C 8B 42 08 4C 39 02 74 13 49 8B 50 F8 48 85 D2 74 0A 48 8B 01 48 39 42 08 0F 94 C0 C3"
#include "../../shared/tests/code_ready_body.h"
